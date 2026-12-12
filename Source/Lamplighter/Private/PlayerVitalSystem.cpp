#include "PlayerVitalSystem.h"

#include "Combat/CombatCueSubsystem.h"
#include "Combat/DeathPipelineSubsystem.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "BaublesSystem.h"
#include "CollisionShape.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GAS/CharacterAttributeSet.h"
#include "GAS/CharacterGameplayEffects.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "MobCharacter.h"
#include "PlayerViewModel.h"
#include "TimerManager.h"
#include "Simulation/WorldSimulationSubsystem.h"
#include "WorldGenerator.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

UPlayerVitalSystem::UPlayerVitalSystem()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.25f; // Tick 4 times/sec for regen
}

void UPlayerVitalSystem::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		if (UWorldSimulationSubsystem* Simulation = World->GetSubsystem<UWorldSimulationSubsystem>())
		{
			Simulation->RegisterCadenceReceiver(ELegacySimulationProbe::PlayerVitals, this);
		}
	}

	if (ResolveAbilitySystem())
	{
		InitializeGAS();
	}
	else
	{
		// Legacy fallback for Pawns without an ability system.
		CurrentHealth = MaxHealth;
		CurrentStamina = MaxStamina;
		bIsAlive = true;
		OnHealthChanged.Broadcast(CurrentHealth, MaxHealth, 0.0f);
		OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	}

	XPToNextLevel = CalculateXPForLevel(Level);
	RecalculateXPProgress();
}

void UPlayerVitalSystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RespawnTimerHandle);
		if (UWorldSimulationSubsystem* Simulation = World->GetSubsystem<UWorldSimulationSubsystem>())
		{
			Simulation->UnregisterCadenceReceiver(ELegacySimulationProbe::PlayerVitals, this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void UPlayerVitalSystem::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UPlayerVitalSystem::TickComponent);
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (UWorld* World = GetWorld())
	{
		if (UWorldSimulationSubsystem* Simulation = World->GetSubsystem<UWorldSimulationSubsystem>())
		{
			if (!Simulation->ShouldRunLegacyCadence(ELegacySimulationProbe::PlayerVitals))
			{
				return;
			}
			Simulation->RecordLegacyExecution(ELegacySimulationProbe::PlayerVitals);
		}
	}

	if (bIsAlive)
	{
		ProcessRegen(DeltaTime);
		ProcessStaminaRegen(DeltaTime);
	}
}

void UPlayerVitalSystem::HandleSimulationCadence(
	const ELegacySimulationProbe Probe,
	const double StepSeconds)
{
	if (Probe == ELegacySimulationProbe::PlayerVitals && bIsAlive)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(UPlayerVitalSystem::HandleSimulationCadence);
		ProcessRegen(static_cast<float>(StepSeconds));
		ProcessStaminaRegen(static_cast<float>(StepSeconds));
	}
}

// ==================== GAS ====================

bool UPlayerVitalSystem::ResolveAbilitySystem()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return false;
	}

	AbilitySystemComponent = Owner->FindComponentByClass<UAbilitySystemComponent>();
	if (!AbilitySystemComponent)
	{
		AbilitySystemComponent = NewObject<UAbilitySystemComponent>(Owner, TEXT("PlayerAbilitySystem"));
		if (!AbilitySystemComponent)
		{
			return false;
		}
		AbilitySystemComponent->SetIsReplicated(true);
		AbilitySystemComponent->RegisterComponent();
	}

	AbilitySystemComponent->InitAbilityActorInfo(Owner, Owner);

	AttributeSet = const_cast<UCharacterAttributeSet*>(
		AbilitySystemComponent->GetSet<UCharacterAttributeSet>());
	if (!AttributeSet)
	{
		AttributeSet = NewObject<UCharacterAttributeSet>(Owner, TEXT("PlayerCharacterAttributes"));
		if (!AttributeSet)
		{
			return false;
		}
		AbilitySystemComponent->AddAttributeSetSubobject(AttributeSet.Get());
	}

	return true;
}

void UPlayerVitalSystem::InitializeGAS()
{
	if (!AbilitySystemComponent || !AttributeSet)
	{
		return;
	}

	UAbilitySystemGlobals::Get().InitGlobalData();

	AttributeSet->InitializeAttributes(
		MaxHealth,
		MaxStamina,
		Armor,
		AttackPower,
		ResolveMoveSpeed());

	MaxHealth = AttributeSet->GetMaxHealth();
	MaxStamina = AttributeSet->GetMaxStamina();
	CurrentHealth = AttributeSet->GetHealth();
	CurrentStamina = AttributeSet->GetStamina();
	bGASInitialized = true;

	RegisterGASDelegates();

	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth, 0.0f);
	OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
}

void UPlayerVitalSystem::RegisterGASDelegates()
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UCharacterAttributeSet::GetHealthAttribute())
		.AddUObject(this, &UPlayerVitalSystem::OnHealthAttributeChanged);

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UCharacterAttributeSet::GetMaxHealthAttribute())
		.AddUObject(this, &UPlayerVitalSystem::OnMaxHealthAttributeChanged);

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UCharacterAttributeSet::GetStaminaAttribute())
		.AddUObject(this, &UPlayerVitalSystem::OnStaminaAttributeChanged);

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UCharacterAttributeSet::GetMaxStaminaAttribute())
		.AddUObject(this, &UPlayerVitalSystem::OnMaxStaminaAttributeChanged);

	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UCharacterAttributeSet::GetMoveSpeedAttribute())
		.AddUObject(this, &UPlayerVitalSystem::OnMoveSpeedAttributeChanged);
}

float UPlayerVitalSystem::ResolveMoveSpeed() const
{
	if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (const UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
		{
			return MoveComp->MaxWalkSpeed;
		}
	}
	return 200.0f;
}

void UPlayerVitalSystem::OnHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	CurrentHealth = Data.NewValue;
	if (AttributeSet)
	{
		MaxHealth = AttributeSet->GetMaxHealth();
	}

	const float Delta = Data.NewValue - Data.OldValue;
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth, -Delta);

	if (CurrentHealth <= 0.0f && bIsAlive)
	{
		HandleDeath(PendingDamageContext);
	}
}

void UPlayerVitalSystem::OnMaxHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	MaxHealth = Data.NewValue;
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth, 0.0f);
}

void UPlayerVitalSystem::OnStaminaAttributeChanged(const FOnAttributeChangeData& Data)
{
	CurrentStamina = Data.NewValue;
	if (AttributeSet)
	{
		MaxStamina = AttributeSet->GetMaxStamina();
	}
	OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
}

void UPlayerVitalSystem::OnMaxStaminaAttributeChanged(const FOnAttributeChangeData& Data)
{
	MaxStamina = Data.NewValue;
	OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
}

void UPlayerVitalSystem::OnMoveSpeedAttributeChanged(const FOnAttributeChangeData& Data)
{
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
		{
			MoveComp->MaxWalkSpeed = FMath::Max(0.0f, Data.NewValue);
		}
	}
}

// ==================== HEALTH ====================

float UPlayerVitalSystem::ApplyDamage(float DamageAmount, AActor* DamageSource)
{
	FDamageContext Context(DamageAmount, EDamageType::Generic, DamageSource);
	Context.Source = DamageSource;
	return ApplyDamageContext(Context);
}

float UPlayerVitalSystem::ApplyDamageContext(const FDamageContext& InContext)
{
	if (!bIsAlive || InContext.Amount <= 0.0f)
	{
		return 0.0f;
	}

	// The loading screen freezes the pawn while the voxel ring streams in. Incoming damage
	// (persistent mobs, poison, contact) must not kill it behind the screen; damage resumes
	// when the generator releases the player.
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<AWorldGenerator> It(World); It; ++It)
		{
			if (!It->IsPlayerReleased())
			{
				return 0.0f;
			}
			break;
		}
	}

	const bool bUseArmor = !InContext.bIgnoreArmor && LamplighterCombat::UsesArmor(InContext.Type);
	const bool bCanKill = InContext.bCanKill && LamplighterCombat::CanKill(InContext.Type);
	float DamageAmount = InContext.Amount;

	if (bGASInitialized && AbilitySystemComponent && AttributeSet)
	{
		float MitigatedDamage = DamageAmount;
		if (bUseArmor)
		{
			MitigatedDamage = UCharacterAttributeSet::ComputeDamageAfterArmor(
				MitigatedDamage, AttributeSet->GetArmor());
		}
		if (!bCanKill)
		{
			MitigatedDamage = FMath::Min(
				MitigatedDamage,
				FMath::Max(0.0f, AttributeSet->GetHealth() - 1.0f));
		}
		if (MitigatedDamage <= 0.0f)
		{
			return 0.0f;
		}

		const float HealthBefore = AttributeSet->GetHealth();
		PendingDamageContext = InContext;
		CharacterGameplayEffects::ApplyDamage(AbilitySystemComponent, MitigatedDamage);
		PendingDamageContext = FDamageContext();
		const float ActualDamage = FMath::Max(0.0f, HealthBefore - AttributeSet->GetHealth());

		UE_LOG(LogTemp, Log,
			TEXT("PlayerVitals: Took %.1f %s damage (%.1f raw, HP: %.1f/%.1f) Source: %s"),
			ActualDamage,
			*LamplighterCombat::GetDamageTag(InContext.Type).ToString(),
			DamageAmount,
			CurrentHealth,
			MaxHealth,
			InContext.Instigator ? *InContext.Instigator->GetName() : TEXT("None"));

		PublishDamageTaken(InContext, ActualDamage);
		return ActualDamage;
	}

	if (bUseArmor)
	{
		DamageAmount = UCharacterAttributeSet::ComputeDamageAfterArmor(DamageAmount, Armor);
	}
	if (!bCanKill)
	{
		DamageAmount = FMath::Min(DamageAmount, FMath::Max(0.0f, CurrentHealth - 1.0f));
	}

	const float ActualDamage = FMath::Min(DamageAmount, CurrentHealth);
	CurrentHealth = FMath::Max(0.0f, CurrentHealth - DamageAmount);

	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth, ActualDamage);

	UE_LOG(LogTemp, Log,
		TEXT("PlayerVitals: Took %.1f %s damage (HP: %.1f/%.1f) Source: %s"),
		ActualDamage,
		*LamplighterCombat::GetDamageTag(InContext.Type).ToString(),
		CurrentHealth,
		MaxHealth,
		InContext.Instigator ? *InContext.Instigator->GetName() : TEXT("None"));

	PublishDamageTaken(InContext, ActualDamage);

	if (CurrentHealth <= 0.0f && bIsAlive)
	{
		HandleDeath(InContext);
	}

	return ActualDamage;
}

void UPlayerVitalSystem::PublishDamageTaken(const FDamageContext& Context, const float ActualDamage)
{
	if (ActualDamage <= 0.0f)
	{
		return;
	}

	OnPlayerDamaged.Broadcast(Context.Type, ActualDamage);

	UWorld* World = GetWorld();
	UCombatCueSubsystem* Cues = World ? World->GetSubsystem<UCombatCueSubsystem>() : nullptr;
	if (!Cues)
	{
		return;
	}

	FVector Location = Context.HitLocation;
	if (Location.IsNearlyZero())
	{
		Location = GetOwner()
			? GetOwner()->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f)
			: FVector::ZeroVector;
	}
	Cues->PlayImpactCue(Location, Context.Type, !bIsAlive);
}

float UPlayerVitalSystem::Heal(float HealAmount)
{
	if (!bIsAlive || HealAmount <= 0.0f)
	{
		return 0.0f;
	}

	if (bGASInitialized && AbilitySystemComponent && AttributeSet)
	{
		const float HealthBefore = AttributeSet->GetHealth();
		CharacterGameplayEffects::ApplyHealing(AbilitySystemComponent, HealAmount);
		return FMath::Max(0.0f, AttributeSet->GetHealth() - HealthBefore);
	}

	const float ActualHeal = FMath::Min(HealAmount, MaxHealth - CurrentHealth);
	CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + HealAmount);

	if (ActualHeal > 0.0f)
	{
		OnHealthChanged.Broadcast(CurrentHealth, MaxHealth, -ActualHeal);
	}

	return ActualHeal;
}

bool UPlayerVitalSystem::ApplyBurning(const float DurationSeconds, const float DamagePerTick)
{
	if (!bGASInitialized || !AbilitySystemComponent || !bIsAlive)
	{
		return false;
	}
	return CharacterGameplayEffects::ApplyBurning(
		AbilitySystemComponent, DamagePerTick, DurationSeconds).IsValid();
}

bool UPlayerVitalSystem::ApplyPoison(const float DurationSeconds, const float DamagePerTick)
{
	if (!bGASInitialized || !AbilitySystemComponent || !bIsAlive)
	{
		return false;
	}
	return CharacterGameplayEffects::ApplyPoisoning(
		AbilitySystemComponent, DamagePerTick, DurationSeconds).IsValid();
}

void UPlayerVitalSystem::ClearDamageOverTime()
{
	if (bGASInitialized && AbilitySystemComponent)
	{
		AbilitySystemComponent->RemoveActiveGameplayEffectBySourceEffect(
			UCharacterBurningEffect::StaticClass(), nullptr);
		AbilitySystemComponent->RemoveActiveGameplayEffectBySourceEffect(
			UCharacterPoisoningEffect::StaticClass(), nullptr);
	}
}

void UPlayerVitalSystem::Kill()
{
	if (!bIsAlive)
	{
		return;
	}

	FDamageContext Context;
	Context.Type = EDamageType::Generic;

	if (bGASInitialized && AbilitySystemComponent && AttributeSet)
	{
		const float RemainingHealth = AttributeSet->GetHealth();
		if (RemainingHealth > 0.0f)
		{
			PendingDamageContext = Context;
			CharacterGameplayEffects::ApplyDamage(AbilitySystemComponent, RemainingHealth);
			PendingDamageContext = FDamageContext();
		}
		if (bIsAlive)
		{
			HandleDeath(Context);
		}
		return;
	}

	CurrentHealth = 0.0f;
	HandleDeath(Context);
}

void UPlayerVitalSystem::Respawn(const FVector& SpawnLocation)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RespawnTimerHandle);
	}

	ClearDamageOverTime();
	bIsAlive = true;

	if (bGASInitialized && AttributeSet)
	{
		AttributeSet->SetHealth(AttributeSet->GetMaxHealth());
		AttributeSet->SetStamina(AttributeSet->GetMaxStamina());
		CurrentHealth = AttributeSet->GetHealth();
		CurrentStamina = AttributeSet->GetStamina();
	}
	else
	{
		CurrentHealth = MaxHealth;
		CurrentStamina = MaxStamina;
		OnHealthChanged.Broadcast(CurrentHealth, MaxHealth, 0.0f);
		OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	}

	// Drop some XP on death (Minecraft mechanic: lose levels)
	const int32 XPLost = FMath::Min(Level * 7, CurrentXP);
	CurrentXP = FMath::Max(0, CurrentXP - XPLost);

	// Recalculate level from remaining XP
	Level = 0;
	XPToNextLevel = CalculateXPForLevel(0);
	int32 TempXP = CurrentXP;
	while (TempXP >= XPToNextLevel)
	{
		TempXP -= XPToNextLevel;
		Level++;
		XPToNextLevel = CalculateXPForLevel(Level);
	}
	CurrentXP = TempXP;
	RecalculateXPProgress();

	// Teleport and restore movement.
	if (AActor* Owner = GetOwner())
	{
		Owner->SetActorLocation(SpawnLocation, false, nullptr, ETeleportType::TeleportPhysics);
		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
			{
				MoveComp->StopMovementImmediately();
				MoveComp->SetMovementMode(MOVE_Walking);
			}
		}
	}

	OnXPChanged.Broadcast(CurrentXP, XPToNextLevel, Level);

	UE_LOG(LogTemp, Log, TEXT("PlayerVitals: Respawned at %s (Lost %d XP, Level: %d)"),
		*SpawnLocation.ToString(), XPLost, Level);
}

void UPlayerVitalSystem::RestoreSaveState(
	const float InHealth,
	const float InStamina,
	const float InArmor,
	const int32 InCurrentXP,
	const int32 InLevel,
	const int32 InXPToNextLevel)
{
	bIsAlive = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RespawnTimerHandle);
	}

	SetArmor(InArmor);

	if (bGASInitialized && AttributeSet)
	{
		AttributeSet->SetHealth(FMath::Clamp(InHealth, 1.0f, AttributeSet->GetMaxHealth()));
		AttributeSet->SetStamina(FMath::Clamp(InStamina, 0.0f, AttributeSet->GetMaxStamina()));
		CurrentHealth = AttributeSet->GetHealth();
		CurrentStamina = AttributeSet->GetStamina();
		MaxHealth = AttributeSet->GetMaxHealth();
		MaxStamina = AttributeSet->GetMaxStamina();
	}
	else
	{
		CurrentHealth = FMath::Clamp(InHealth, 1.0f, MaxHealth);
		CurrentStamina = FMath::Clamp(InStamina, 0.0f, MaxStamina);
	}

	CurrentXP = FMath::Max(0, InCurrentXP);
	Level = FMath::Max(0, InLevel);
	XPToNextLevel = InXPToNextLevel > 0 ? InXPToNextLevel : CalculateXPForLevel(Level);
	RecalculateXPProgress();

	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
		{
			MoveComp->SetMovementMode(MOVE_Walking);
		}
	}

	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth, 0.0f);
	OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	OnXPChanged.Broadcast(CurrentXP, XPToNextLevel, Level);

	UE_LOG(LogTemp, Log,
		TEXT("PlayerVitals: Restored save state (HP %.1f/%.1f, stamina %.1f, armor %.1f, level %d, XP %d/%d)."),
		CurrentHealth, MaxHealth, CurrentStamina, GetArmorValue(), Level, CurrentXP, XPToNextLevel);
}

void UPlayerVitalSystem::HandleDeath(const FDamageContext& Context)
{
	if (!bIsAlive)
	{
		return;
	}
	bIsAlive = false;

	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
		{
			MoveComp->StopMovementImmediately();
			MoveComp->DisableMovement();
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("PlayerVitals: Player died!"));
	if (UWorld* World = GetWorld())
	{
		if (UDeathPipelineSubsystem* Deaths = World->GetSubsystem<UDeathPipelineSubsystem>())
		{
			Deaths->ReportDeath(FDeathEvent(
				GetOwner(),
				Context.Instigator,
				Context.Type,
				true,
				GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector,
				World->GetTimeSeconds()));
		}
	}
	OnPlayerDied.Broadcast();

	if (bAutoRespawn)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(RespawnTimerHandle);
			World->GetTimerManager().SetTimer(
				RespawnTimerHandle,
				this,
				&UPlayerVitalSystem::HandleRespawnTimer,
				FMath::Max(0.5f, RespawnDelaySeconds),
				false);
		}
	}
}

void UPlayerVitalSystem::HandleRespawnTimer()
{
	if (bIsAlive)
	{
		return;
	}

	FVector DeathLocation = GetOwner()
		? GetOwner()->GetActorLocation()
		: FVector::ZeroVector;
	FVector SpawnLocation = DeathLocation + FVector(0.0f, 0.0f, 300.0f);

	if (UWorld* World = GetWorld())
	{
		AWorldGenerator* WorldGen = nullptr;
		for (TActorIterator<AWorldGenerator> It(World); It; ++It)
		{
			WorldGen = *It;
			break;
		}

		if (WorldGen)
		{
			const float BlockScale = WorldGen->BlockScale;
			const int32 VoxelX = FMath::FloorToInt(DeathLocation.X / BlockScale);
			const int32 VoxelY = FMath::FloorToInt(DeathLocation.Y / BlockScale);
			const int32 SurfaceZ = WorldGen->GetPredictedTerrainHeight(VoxelX, VoxelY);
			// Respawn above the terrain at the death column. PlayerStart may be at the
			// origin and under the world in a streamed voxel level.
			SpawnLocation = FVector(
				DeathLocation.X,
				DeathLocation.Y,
				(static_cast<float>(SurfaceZ) + 2.0f) * BlockScale);

			// Ask the generator to generate that column and place the pawn on collision-ready
			// ground. If it cannot yet, keep the death screen and retry shortly instead of
			// dropping the player through unloaded terrain.
			APawn* Pawn = Cast<APawn>(GetOwner());
			if (Pawn && WorldGen->PlacePlayerAtSafeLocation(SpawnLocation))
			{
				SpawnLocation = Pawn->GetActorLocation();
			}
			else if (UWorld* RetryWorld = GetWorld())
			{
				RetryWorld->GetTimerManager().SetTimer(
					RespawnTimerHandle,
					this,
					&UPlayerVitalSystem::HandleRespawnTimer,
					0.5f,
					false);
				return;
			}
		}
	}

	Respawn(SpawnLocation);
}

void UPlayerVitalSystem::ProcessRegen(float DeltaTime)
{
	if (!bRegenEnabled || CurrentHealth >= MaxHealth)
	{
		RegenAccumulator = 0.0f;
		return;
	}

	RegenAccumulator += RegenRate * DeltaTime;
	if (RegenAccumulator >= 1.0f)
	{
		const float HealAmount = FMath::FloorToFloat(RegenAccumulator);
		RegenAccumulator -= HealAmount;
		Heal(HealAmount);
	}
}

// ==================== STAMINA ====================

void UPlayerVitalSystem::ProcessStaminaRegen(float DeltaTime)
{
	if (!bStaminaRegenEnabled || CurrentStamina >= MaxStamina)
	{
		StaminaRegenAccumulator = 0.0f;
		return;
	}

	StaminaRegenAccumulator += StaminaRegenRate * DeltaTime;
	if (StaminaRegenAccumulator >= 1.0f)
	{
		const float RestoreAmount = FMath::FloorToFloat(StaminaRegenAccumulator);
		StaminaRegenAccumulator -= RestoreAmount;
		RestoreStamina(RestoreAmount);
	}
}

bool UPlayerVitalSystem::ConsumeStamina(float Amount)
{
	if (!bIsAlive || Amount <= 0.0f)
	{
		return false;
	}

	if (bGASInitialized && AttributeSet)
	{
		const float Before = AttributeSet->GetStamina();
		if (Before < Amount)
		{
			return false;
		}
		AttributeSet->SetStamina(Before - Amount);
		CurrentStamina = AttributeSet->GetStamina();
		return true;
	}

	if (CurrentStamina < Amount)
	{
		return false;
	}
	CurrentStamina -= Amount;
	OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	return true;
}

float UPlayerVitalSystem::RestoreStamina(float Amount)
{
	if (Amount <= 0.0f)
	{
		return 0.0f;
	}

	if (bGASInitialized && AttributeSet)
	{
		const float Before = AttributeSet->GetStamina();
		AttributeSet->SetStamina(FMath::Min(AttributeSet->GetMaxStamina(), Before + Amount));
		CurrentStamina = AttributeSet->GetStamina();
		return FMath::Max(0.0f, CurrentStamina - Before);
	}

	const float Before = CurrentStamina;
	CurrentStamina = FMath::Min(MaxStamina, CurrentStamina + Amount);
	const float Restored = CurrentStamina - Before;
	if (Restored > 0.0f)
	{
		OnStaminaChanged.Broadcast(CurrentStamina, MaxStamina);
	}
	return Restored;
}

// ==================== COMBAT ====================

void UPlayerVitalSystem::SetArmor(float NewArmor)
{
	Armor = FMath::Clamp(NewArmor, 0.0f, 20.0f);
	if (bGASInitialized && AttributeSet)
	{
		AttributeSet->SetArmor(Armor);
	}
}

float UPlayerVitalSystem::GetArmorValue() const
{
	return (bGASInitialized && AttributeSet) ? AttributeSet->GetArmor() : Armor;
}

void UPlayerVitalSystem::SetAttackPower(float NewAttackPower)
{
	AttackPower = FMath::Max(0.0f, NewAttackPower);
	if (bGASInitialized && AttributeSet)
	{
		AttributeSet->SetAttackPower(AttackPower);
	}
}

float UPlayerVitalSystem::GetAttackPowerValue() const
{
	return (bGASInitialized && AttributeSet) ? AttributeSet->GetAttackPower() : AttackPower;
}

AMobCharacter* UPlayerVitalSystem::FindMeleeTarget(
	APlayerController* PlayerController,
	APawn* Instigator,
	const float Range)
{
	if (!Instigator)
	{
		return nullptr;
	}

	UWorld* World = Instigator->GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FVector ViewLocation = Instigator->GetActorLocation();
	FRotator ViewRotation = Instigator->GetActorRotation();
	if (PlayerController)
	{
		PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
	}

	const FVector ViewDirection = ViewRotation.Vector();
	const FVector TraceEnd = ViewLocation + ViewDirection * Range;

	FCollisionQueryParams Params(FName(TEXT("PlayerMeleeFindTarget")), false, Instigator);
	Params.AddIgnoredActor(Instigator);

	// Forgiving pawn-only sweep; the line-of-sight check below rejects mobs behind terrain.
	FHitResult PawnHit;
	const bool bPawnHit = World->SweepSingleByChannel(
		PawnHit,
		ViewLocation,
		TraceEnd,
		FQuat::Identity,
		ECC_Pawn,
		FCollisionShape::MakeSphere(35.0f),
		Params);
	if (!bPawnHit)
	{
		return nullptr;
	}

	AMobCharacter* Mob = Cast<AMobCharacter>(PawnHit.GetActor());
	if (!Mob || !Mob->bIsAlive)
	{
		return nullptr;
	}

	const FVector ToMob = (Mob->GetActorLocation() - ViewLocation).GetSafeNormal();
	if (FVector::DotProduct(ViewDirection, ToMob) < 0.35f)
	{
		return nullptr;
	}

	FHitResult LineOfSightHit;
	const bool bBlocked = World->LineTraceSingleByChannel(
		LineOfSightHit,
		ViewLocation,
		Mob->GetActorLocation(),
		ECC_Visibility,
		Params);
	if (bBlocked && LineOfSightHit.GetActor() != Mob)
	{
		return nullptr;
	}

	return Mob;
}

bool UPlayerVitalSystem::TryMeleeAttack()
{
	if (!bEnableMeleeAttack || !bIsAlive)
	{
		return false;
	}

	APawn* PlayerPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();
	if (!PlayerPawn || !World)
	{
		return false;
	}

	APlayerController* PlayerController = Cast<APlayerController>(PlayerPawn->GetController());
	if (PlayerController && PlayerController->bShowMouseCursor)
	{
		// Do not attack through an open inventory or pause menu.
		return false;
	}

	const double Now = World->GetTimeSeconds();
	if (Now - LastMeleeAttackTime < MeleeAttackCooldown)
	{
		return false;
	}

	AMobCharacter* Mob = FindMeleeTarget(PlayerController, PlayerPawn, MeleeAttackRange);
	if (!Mob)
	{
		return false;
	}

	LastMeleeAttackTime = Now;

	float Damage = UnarmedAttackDamage;
	if (const UBaublesSystem* Baubles = PlayerPawn->FindComponentByClass<UBaublesSystem>())
	{
		Damage = FMath::Max(Damage, Baubles->GetAttackDamage());
	}
	Damage += FMath::Max(0.0f, GetAttackPowerValue() - 1.0f);

	const float Dealt = [&]()
	{
		FDamageContext Context(Damage, EDamageType::Melee, PlayerPawn);
		Context.Source = PlayerPawn;
		return Mob->ApplyMobDamageContext(Context);
	}();

	for (TActorIterator<APlayerViewModel> It(World); It; ++It)
	{
		It->PlayActiveSwingMontage();
		break;
	}

	if (Dealt > 0.0f)
	{
		OnPlayerMeleeHit.Broadcast(Mob, Dealt, EDamageType::Melee);
		if (UCombatCueSubsystem* Cues = World->GetSubsystem<UCombatCueSubsystem>())
		{
			Cues->PlayImpactCue(
				Mob->GetActorLocation() + FVector(0.0f, 0.0f, 40.0f),
				EDamageType::Melee,
				!Mob->bIsAlive);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("PlayerMelee: hit %s for %.1f (requested %.1f)"),
		*Mob->GetName(), Dealt, Damage);
	return true;
}

// ==================== XP ====================

void UPlayerVitalSystem::AddXP(int32 Amount)
{
	if (Amount <= 0 || !bIsAlive)
	{
		return;
	}

	CurrentXP += Amount;

	// Level-up loop
	while (CurrentXP >= XPToNextLevel)
	{
		CurrentXP -= XPToNextLevel;
		Level++;
		XPToNextLevel = CalculateXPForLevel(Level);

		UE_LOG(LogTemp, Log, TEXT("PlayerVitals: LEVEL UP! Now Level %d (Next: %d XP)"), Level, XPToNextLevel);
		OnLevelUp.Broadcast(Level);
	}

	RecalculateXPProgress();
	OnXPChanged.Broadcast(CurrentXP, XPToNextLevel, Level);
}

int32 UPlayerVitalSystem::CalculateXPForLevel(int32 InLevel)
{
	// Simplified Minecraft XP curve
	if (InLevel < 16)
	{
		return 2 * InLevel + 7;
	}
	else if (InLevel < 31)
	{
		return 5 * InLevel - 38;
	}
	else
	{
		return 9 * InLevel - 158;
	}
}

void UPlayerVitalSystem::RecalculateXPProgress()
{
	XPProgress = (XPToNextLevel > 0) ? static_cast<float>(CurrentXP) / static_cast<float>(XPToNextLevel) : 0.0f;
}
