#include "MobCharacter.h"

#include "Audio/GameplayAudioSubsystem.h"
#include "MobAIController.h"
#include "MobProjectile.h"
#include "WorldGenerator.h"
#include "DayNightCycleSystem.h"
#include "BlockItemPickup.h"
#include "PlayerVitalSystem.h"
#include "XPOrbPickup.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/VoxelPathfinder.h"
#include "Simulation/WorldSimulationSubsystem.h"
#include "World/EntityRecordSubsystem.h"
#include "Combat/DeathPipelineSubsystem.h"
#include "GAS/CharacterAttributeSet.h"
#include "GAS/CharacterGameplayEffects.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

AMobCharacter::AMobCharacter()
{
	// ADR-0009: behavior decisions live in AMobAIController + StateTree.
	PrimaryActorTick.bCanEverTick = false;
	AIControllerClass = AMobAIController::StaticClass();

	// Configure character movement for voxel world navigation
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->MaxWalkSpeed = 200.0f;
		MoveComp->MaxStepHeight = 105.0f; // Can step up 1 block (100cm + margin)
		MoveComp->JumpZVelocity = 500.0f; // Jump roughly 1 block high
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.0f, 360.0f, 0.0f);
		MoveComp->GravityScale = 1.5f;
		// Runtime-spawned mobs do not get an AI controller from AutoPossessAI=PlacedInWorld.
		// Without this, AddMovementInput, LaunchCharacter and knockback are never simulated.
		MoveComp->bRunPhysicsWithNoController = true;
	}

	// Set collision capsule for mob
	GetCapsuleComponent()->SetCapsuleHalfHeight(90.0f);
	GetCapsuleComponent()->SetCapsuleRadius(40.0f);

	// The Blender exports face +Y; the character moves along +X.
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		MeshComponent->SetRelativeRotation(FRotator(0.0f, MeshYawOffsetDegrees, 0.0f));
		MeshComponent->SetRelativeLocation(FVector(
			0.0f,
			0.0f,
			-GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	}

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	AttributeSet = CreateDefaultSubobject<UCharacterAttributeSet>(TEXT("CharacterAttributes"));
}

void AMobCharacter::BeginPlay()
{
	Super::BeginPlay();

	InitializeAbilitySystem();
	InitializeGASAttributes();

	// Blueprint children can override the movement defaults; make movement independent of
	// possession at runtime so wandering and knockback always simulate.
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bRunPhysicsWithNoController = true;
	}

	// Placed mobs (POI nests, hand-authored encounters) do not go through the spawner's
	// InitializeMob call. Resolve the world generator and apply the type definition once.
	if (!WorldGenerator.IsValid())
	{
		if (AWorldGenerator* Found = Cast<AWorldGenerator>(
			UGameplayStatics::GetActorOfClass(this, AWorldGenerator::StaticClass())))
		{
			InitializeMob(MobType, Found);
		}
	}
	ApplyMeshYawOffset();
	ApplyMeshGroundOffset();

	GoalScheduler.Reset(EMobAIState::Idle);
	MemoryBank.Reset();
	SensorTimer = static_cast<float>(GetUniqueID() % 11) * 0.01f;
	bWanderAvailable = false;
	bWanderActive = false;
	WanderTimer = 0.0f;

	// ADR-0009: replace Tick with reduced-frequency timers (bCanEverTick = false).
	UWorld* World = GetWorld();
	if (World)
	{
		// Sunlight burn check every 1.0s
		World->GetTimerManager().SetTimer(
			SunlightBurnTimerHandle, this, &AMobCharacter::ProcessSunlightBurningTimer, 1.0f, true);

		// Mob update (AI + spider climb + anim state) at 10 Hz
		World->GetTimerManager().SetTimer(
			MobUpdateTimerHandle, this, &AMobCharacter::MobUpdateTimer, 0.1f, true);

		if (UEntityRecordSubsystem* Records = World->GetSubsystem<UEntityRecordSubsystem>())
		{
			if (bEntityIdAssigned)
			{
				Records->RegisterActiveActor(this);
			}
			else
			{
				Records->RegisterActor(this);
			}
		}
	}
}

void AMobCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UEntityRecordSubsystem* Records = World->GetSubsystem<UEntityRecordSubsystem>())
		{
			Records->UnregisterActiveActor(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AMobCharacter::ProcessSunlightBurningTimer()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AMobCharacter::ProcessSunlightBurningTimer);
	if (UWorld* World = GetWorld())
	{
		if (UWorldSimulationSubsystem* Simulation = World->GetSubsystem<UWorldSimulationSubsystem>())
		{
			Simulation->RecordLegacyExecution(ELegacySimulationProbe::MobSunlight);
		}
	}
	UpdateSunlightBurnState();
}

void AMobCharacter::MobUpdateTimer()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AMobCharacter::MobUpdateTimer);
	UWorld* World = GetWorld();
	if (World)
	{
		if (UWorldSimulationSubsystem* Simulation = World->GetSubsystem<UWorldSimulationSubsystem>())
		{
			Simulation->RecordLegacyExecution(ELegacySimulationProbe::MobUpdate);
		}
	}
	if (!bIsAlive)
	{
		return;
	}

	// Minecraft Mob.checkDespawn: natural mobs far from every player and idle eventually
	// despawn; persistent POI/boss/Angel records never do.
	const double NowSeconds = World ? World->GetTimeSeconds() : 0.0;
	const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const float DistanceToPlayer = PlayerPawn
		? FVector::Dist2D(GetActorLocation(), PlayerPawn->GetActorLocation())
		: MAX_FLT;
	const AActor* Target = MemoryBank.GetActor(EMobMemoryType::TargetActor, NowSeconds);
	if (Target || DistanceToPlayer <= SoftDespawnDistance)
	{
		NoActionTime = 0.0f;
	}
	else
	{
		NoActionTime += 0.1f;
	}

	if (ShouldSoftDespawn(
		bPersistent,
		NoActionTime,
		DistanceToPlayer,
		SoftDespawnDistance,
		SoftDespawnTime,
		EntityId))
	{
		DespawnNaturally();
		return;
	}

	// A mob that fell out of the bottom of the world must not stay alive/fall forever.
	const FVector CurrentLocation = GetActorLocation();
	const bool bFalling = GetCharacterMovement() && GetCharacterMovement()->IsFalling();
	if ((bFalling || CurrentLocation.Z < 1000.0f) && WorldGenerator.IsValid())
	{
		const float BlockScale = WorldGenerator->BlockScale;
		const int32 VoxelX = FMath::FloorToInt(CurrentLocation.X / BlockScale);
		const int32 VoxelY = FMath::FloorToInt(CurrentLocation.Y / BlockScale);
		const int32 PredictedHeight = WorldGenerator->GetPredictedTerrainHeight(VoxelX, VoxelY);
		if (CurrentLocation.Z < (static_cast<float>(PredictedHeight) - 20.0f) * BlockScale)
		{
			if (World)
			{
				if (UEntityRecordSubsystem* Records = World->GetSubsystem<UEntityRecordSubsystem>())
				{
					Records->RemoveRecord(EntityId);
				}
			}
			Destroy();
			return;
		}
	}

	// Entity simulation is gated by chunk tickets. A loaded/visible chunk is not necessarily
	// entity-ticking; keep animation data current but run no AI, movement, or climb in it.
	if (WorldGenerator.IsValid()
		&& !WorldGenerator->IsWorldLocationEntityTicking(GetActorLocation()))
	{
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			Speed = MoveComp->Velocity.Size2D();
			bIsFalling = MoveComp->IsFalling();
		}
		return;
	}

	// Spider wall climbing
	ProcessSpiderClimbing(0.1f);

	// Sync perceived target from the AIController (UAIPerceptionComponent).
	if (AMobAIController* AIC = Cast<AMobAIController>(GetController()))
	{
		CurrentTarget = AIC->GetPerceivedTarget();
	}

	// AI state machine (reduced frequency) — custom components own their own decisions.
	if (!MobDefinition.bUseCustomBehavior)
	{
		TickAIStateMachine(0.1f);
	}

	// Update animation-facing state for ABP_Mob_Base
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		Speed = MoveComp->Velocity.Size2D();
		bIsFalling = MoveComp->IsFalling();
	}
}

FMobDefinition AMobCharacter::GetDefaultMobDefinition(const EMobType InType)
{
	return FMobDefinition::GetDefaultDefinition(InType);
}

#if WITH_EDITOR
void AMobCharacter::PostCDOCompiled(const FPostCDOCompiledContext& Context)
{
	Super::PostCDOCompiled(Context);

	// A legacy Blueprint may serialize an out-of-range type (Skeleton used to be 5). Clamp it
	// before rebuilding the definition so a future enum expansion cannot make it worse.
	if (static_cast<uint8>(MobType) > static_cast<uint8>(EMobType::WeepingAngel))
	{
		MobType = EMobType::RockElemental;
	}
	MobDefinition = FMobDefinition::GetDefaultDefinition(MobType);
}
#endif

void AMobCharacter::ResetMobDefinitionToDefault()
{
	MobDefinition = FMobDefinition::GetDefaultDefinition(MobType);
	bPersistent = MobDefinition.bPersistent;
}

void AMobCharacter::InitializeMob(EMobType InType, AWorldGenerator* InWorldGen)
{
	MobType = InType;
	WorldGenerator = InWorldGen;
	MobDefinition = FMobDefinition::GetDefaultDefinition(InType);
	bPersistent = MobDefinition.bPersistent;
	NoActionTime = 0.0f;
	ProvokedUntilSeconds = 0.0;
	InitializeAbilitySystem();
	InitializeGASAttributes();
	CurrentHealth = AttributeSet ? AttributeSet->GetHealth() : MobDefinition.MaxHealth;
	bIsAlive = true;
	CurrentAIState = EMobAIState::Idle;

	// Configure movement speed from definition
	ApplyEffectiveMoveSpeed();

	// Spiders are wider and shorter
	if (InType == EMobType::Spider)
	{
		GetCapsuleComponent()->SetCapsuleHalfHeight(50.0f);
		GetCapsuleComponent()->SetCapsuleRadius(60.0f);
	}
	else if (InType == EMobType::WeepingAngel)
	{
		GetCapsuleComponent()->SetCapsuleHalfHeight(95.0f);
		GetCapsuleComponent()->SetCapsuleRadius(38.0f);
	}

	// Capsule size can change per type; re-align the mesh feet with its bottom.
	ApplyMeshYawOffset();
	ApplyMeshGroundOffset();

	UE_LOG(LogTemp, Log, TEXT("MobCharacter: Initialized %s (HP: %.0f, Speed: %.0f)"),
		*StaticEnum<EMobType>()->GetDisplayNameTextByValue(static_cast<int64>(InType)).ToString(),
		CurrentHealth, MobDefinition.MoveSpeed);

	if (UWorld* World = GetWorld())
	{
		if (UEntityRecordSubsystem* Records = World->GetSubsystem<UEntityRecordSubsystem>())
		{
			Records->UpdateRecordFromActor(this);
		}
	}
}

void AMobCharacter::GetMobTexturePaths(EMobType InType, FString& OutBaseColor, FString& OutNormal, FString& OutSpecular)
{
	FString FolderName;
	FString AssetName;

	switch (InType)
	{
	case EMobType::RockElemental:
	case EMobType::EyeElemental:
		// Elementals are static-mesh mobs with their own PBR materials; no Patrix entity sheet.
		OutBaseColor.Reset();
		OutNormal.Reset();
		OutSpecular.Reset();
		return;
	case EMobType::Spider:
		FolderName = TEXT("spider");
		AssetName = TEXT("spider");
		break;
	case EMobType::Creeper:
		FolderName = TEXT("creeper");
		AssetName = TEXT("creeper");
		break;
	case EMobType::WeepingAngel:
		FolderName = TEXT("weeping_angel");
		AssetName = TEXT("weeping_angel");
		break;
	default:
		OutBaseColor.Reset();
		OutNormal.Reset();
		OutSpecular.Reset();
		return;
	}

	OutBaseColor = FString::Printf(TEXT("/Game/Patrix_Texture_Pack/textures/entity/%s/%s.%s"), *FolderName, *AssetName, *AssetName);
	OutNormal = FString::Printf(TEXT("/Game/Patrix_Texture_Pack/textures/entity/%s/%s_n.%s_n"), *FolderName, *AssetName, *AssetName);
	OutSpecular = FString::Printf(TEXT("/Game/Patrix_Texture_Pack/textures/entity/%s/%s_s.%s_s"), *FolderName, *AssetName, *AssetName);
}

void AMobCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsAlive)
	{
		return;
	}

	ProcessSunlightBurning(DeltaTime);
	ProcessSpiderClimbing(DeltaTime);
	TickAIStateMachine(DeltaTime);
}

// ==================== HEALTH ====================

float AMobCharacter::ApplyMobDamage(float DamageAmount, AActor* DamageSource, const bool bIgnoreArmor)
{
	FDamageContext Context(DamageAmount, EDamageType::Generic, DamageSource);
	Context.Source = DamageSource;
	Context.bIgnoreArmor = bIgnoreArmor;
	return ApplyMobDamageContext(Context);
}

float AMobCharacter::ApplyMobDamageContext(const FDamageContext& InContext)
{
	if (!bIsAlive || InContext.Amount <= 0.0f || MobDefinition.bInvulnerable)
	{
		return 0.0f;
	}

	const bool bUseArmor = !InContext.bIgnoreArmor && LamplighterCombat::UsesArmor(InContext.Type);
	const bool bCanKill = InContext.bCanKill && LamplighterCombat::CanKill(InContext.Type);

	float DamageAmount = InContext.Amount;
	if (bUseArmor && AttributeSet)
	{
		DamageAmount = UCharacterAttributeSet::ComputeDamageAfterArmor(
			DamageAmount, AttributeSet->GetArmor());
	}
	if (!bCanKill)
	{
		const float CurrentForFloor = (bAbilitySystemInitialized && AttributeSet)
			? AttributeSet->GetHealth()
			: CurrentHealth;
		DamageAmount = FMath::Min(DamageAmount, FMath::Max(0.0f, CurrentForFloor - 1.0f));
	}
	if (DamageAmount <= 0.0f)
	{
		return 0.0f;
	}

	float ActualDamage = 0.0f;
	if (bAbilitySystemInitialized && AbilitySystemComponent && AttributeSet)
	{
		const float HealthBefore = AttributeSet->GetHealth();
		PendingDamageInstigator = InContext.Instigator;
		PendingDamageType = InContext.Type;
		CharacterGameplayEffects::ApplyDamage(AbilitySystemComponent, DamageAmount);
		PendingDamageInstigator.Reset();
		PendingDamageType = EDamageType::Generic;
		CurrentHealth = AttributeSet->GetHealth();
		ActualDamage = FMath::Max(0.0f, HealthBefore - CurrentHealth);
	}
	else
	{
		ActualDamage = FMath::Min(DamageAmount, CurrentHealth);
		CurrentHealth -= ActualDamage;
	}

	if (ActualDamage <= 0.0f)
	{
		return 0.0f;
	}

	// Retaliate: the player (or another pawn) that damaged this mob becomes its target.
	if (InContext.Instigator)
	{
		if (const UDayNightCycleSystem* DayNight = GetDayNightCycle();
			LamplighterMobRules::IsDayNeutral(MobType) && DayNight && DayNight->IsDay())
		{
			// Neutral does not mean inert: a hit wakes the boulder/spider for a short window.
			ProvokedUntilSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() + 10.0 : 0.0;
		}
	}
	if (InContext.Instigator && IsAggressionAllowed())
	{
		if (APawn* SourcePawn = Cast<APawn>(InContext.Instigator))
		{
			CurrentTarget = SourcePawn;
			if (UWorld* World = GetWorld())
			{
				MemoryBank.SetTarget(
					SourcePawn,
					SourcePawn->GetActorLocation(),
					World->GetTimeSeconds(),
					TargetMemorySeconds);
			}
			if (!MobDefinition.bUseCustomBehavior)
			{
				CurrentAIState = EMobAIState::Chase;
			}
		}
	}

	// Knockback
	if (InContext.Instigator && bIsAlive)
	{
		const FVector KnockDir = (GetActorLocation() - InContext.Instigator->GetActorLocation()).GetSafeNormal2D();
		LastKnockbackVelocity = KnockDir * 400.0f + FVector(0, 0, 200.0f);
		LaunchCharacter(LastKnockbackVelocity, false, false);
	}

	UE_LOG(LogTemp, Log, TEXT("Mob %s took %.1f %s damage (%.1f raw, HP: %.1f/%.1f)"),
		*GetName(), ActualDamage, *LamplighterCombat::GetDamageTag(InContext.Type).ToString(),
		InContext.Amount, CurrentHealth,
		AttributeSet ? AttributeSet->GetMaxHealth() : MobDefinition.MaxHealth);

	if (CurrentHealth <= 0.0f && bIsAlive)
	{
		HandleDeath(InContext.Instigator, InContext.Type);
	}

	return ActualDamage;
}

bool AMobCharacter::ApplyBurning(const float DurationSeconds, const float DamagePerTick)
{
	if (!bAbilitySystemInitialized || !AbilitySystemComponent || !bIsAlive)
	{
		return false;
	}
	return CharacterGameplayEffects::ApplyBurning(
		AbilitySystemComponent, DamagePerTick, DurationSeconds).IsValid();
}

bool AMobCharacter::ApplyPoison(const float DurationSeconds, const float DamagePerTick)
{
	if (!bAbilitySystemInitialized || !AbilitySystemComponent || !bIsAlive)
	{
		return false;
	}
	return CharacterGameplayEffects::ApplyPoisoning(
		AbilitySystemComponent, DamagePerTick, DurationSeconds).IsValid();
}

bool AMobCharacter::ShouldSoftDespawn(
	const bool bInPersistent,
	const float InNoActionTime,
	const float DistanceToPlayer,
	const float InSoftDespawnDistance,
	const float InSoftDespawnTime,
	const uint64 InEntityId)
{
	if (bInPersistent
		|| DistanceToPlayer <= InSoftDespawnDistance
		|| InNoActionTime < InSoftDespawnTime)
	{
		return false;
	}

	// Deterministic per-entity jitter, so a whole wave does not vanish on the same tick.
	const float DespawnDeadline = InSoftDespawnTime
		+ static_cast<float>(InEntityId % 20);
	return InNoActionTime >= DespawnDeadline;
}

void AMobCharacter::DespawnNaturally()
{
	if (UWorld* World = GetWorld())
	{
		if (UEntityRecordSubsystem* Records = World->GetSubsystem<UEntityRecordSubsystem>())
		{
			Records->RemoveRecord(EntityId);
		}
	}
	Destroy();
}

// ==================== SUNLIGHT ====================

bool AMobCharacter::IsExposedToSky() const
{
	if (!WorldGenerator.IsValid())
	{
		return true;
	}

	const FVector Loc = GetActorLocation();
	const float BlockScale = WorldGenerator->BlockScale;
	const int32 VoxelX = FMath::FloorToInt(Loc.X / BlockScale);
	const int32 VoxelY = FMath::FloorToInt(Loc.Y / BlockScale);
	const int32 VoxelZ = FMath::FloorToInt(Loc.Z / BlockScale);

	// Check every block above the mob up to chunk height
	for (int32 Z = VoxelZ + 1; Z < WorldGenerator->ChunkHeight; ++Z)
	{
		uint8 BlockID = 0;
		if (WorldGenerator->GetVoxelAt(VoxelX, VoxelY, Z, BlockID))
		{
			if (BlockID != 0 && !FBlockHelpers::IsNonSolidBlock(BlockID))
			{
				return false; // Covered by a solid block
			}
		}
	}
	return true;
}

UDayNightCycleSystem* AMobCharacter::GetDayNightCycle() const
{
	if (WorldGenerator.IsValid())
	{
		return WorldGenerator->FindComponentByClass<UDayNightCycleSystem>();
	}
	return nullptr;
}

bool AMobCharacter::IsAggressionAllowed() const
{
	const UDayNightCycleSystem* DayNight = GetDayNightCycle();
	if (!DayNight)
	{
		// Worlds/tests without a day cycle keep the pre-ecology behaviour; the neutrality
		// rule only applies when there is an actual clock to read.
		return true;
	}
	return LamplighterMobRules::IsAggressiveOrProvoked(
		MobType, DayNight->IsNight(), IsProvoked());
}

bool AMobCharacter::IsProvoked() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < ProvokedUntilSeconds;
}

bool AMobCharacter::IsSunlightBurning() const
{
	UDayNightCycleSystem* DayNight = GetDayNightCycle();
	if (!DayNight || !DayNight->IsDay())
	{
		return false;
	}
	// No burning during rain (weather protects mobs, like Minecraft).
	if (DayNight->GetWeatherState() == static_cast<int32>(EWeatherState::Rain))
	{
		return false;
	}
	return IsExposedToSky();
}

void AMobCharacter::UpdateSunlightBurnState()
{
	if (!bIsAlive || !MobDefinition.bBurnsInSunlight || !IsSunlightBurning())
	{
		if (SunBurnHandle.IsValid() && AbilitySystemComponent)
		{
			AbilitySystemComponent->RemoveActiveGameplayEffect(SunBurnHandle);
			SunBurnHandle.Invalidate();
		}
		return;
	}

	if (bAbilitySystemInitialized && AbilitySystemComponent)
	{
		if (!SunBurnHandle.IsValid())
		{
			// Long duration: the handle is removed explicitly when the mob leaves sunlight.
			SunBurnHandle = CharacterGameplayEffects::ApplyBurning(
				AbilitySystemComponent, 1.0f, 60.0f);
		}
	}
	else
	{
		// Legacy fallback for mobs without a GAS.
		ApplyMobDamageContext(FDamageContext(1.0f, EDamageType::Fire));
	}
}

void AMobCharacter::ProcessSunlightBurning(float DeltaTime)
{
	if (!MobDefinition.bBurnsInSunlight)
	{
		UpdateSunlightBurnState();
		return;
	}

	if (!IsSunlightBurning())
	{
		SunBurnAccumulator = 0.0f;
		UpdateSunlightBurnState();
		return;
	}

	// One burn-state refresh per second; the DOT itself ticks through GAS.
	SunBurnAccumulator += DeltaTime;
	if (SunBurnAccumulator >= 1.0f)
	{
		SunBurnAccumulator -= 1.0f;
		UpdateSunlightBurnState();
	}
}

// ==================== SPIDER CLIMBING ====================

void AMobCharacter::ProcessSpiderClimbing(float DeltaTime)
{
	if (!MobDefinition.bCanClimbWalls)
	{
		return;
	}

	if (!WorldGenerator.IsValid())
	{
		return;
	}

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	// Check if there's a wall directly in front of the spider
	const FVector ForwardDir = GetActorForwardVector();
	const FVector TraceStart = GetActorLocation();
	const FVector TraceEnd = TraceStart + ForwardDir * 80.0f;

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	if (GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Params))
	{
		// Wall detected — climb by adding upward velocity (only while airborne or moving into it).
		if (MoveComp->IsFalling() || MoveComp->Velocity.Size2D() > 10.0f)
		{
			MoveComp->Velocity.Z = MobDefinition.MoveSpeed * 0.7f;
		}
	}
}

// ==================== AI STATE MACHINE ====================

APawn* AMobCharacter::FindClosestPlayer() const
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->GetPawn())
	{
		const float Dist = FVector::Dist(GetActorLocation(), PC->GetPawn()->GetActorLocation());
		if (Dist <= MobDefinition.DetectionRange)
		{
			return PC->GetPawn();
		}
	}
	return nullptr;
}

void AMobCharacter::TickAIStateMachine(float DeltaTime)
{
	if (MobDefinition.bUseCustomBehavior)
	{
		return;
	}

	if (!IsAggressionAllowed())
	{
		// Rock Elementals and Spiders are part of the daytime scenery: keep wandering but
		// never acquire, chase or attack the player until nightfall.
		CurrentTarget = nullptr;
		MemoryBank.Clear(EMobMemoryType::TargetActor);
		MemoryBank.Clear(EMobMemoryType::LastSeenLocation);
	}

	RepathTimer = FMath::Max(0.0f, RepathTimer - DeltaTime);
	if (CurrentAIState != EMobAIState::Chase)
	{
		ClearNavigationPath();
	}

	UWorld* World = GetWorld();
	const double NowSeconds = World ? World->GetTimeSeconds() : 0.0;

	WanderTimer += DeltaTime;
	SensorTimer += DeltaTime;
	if (SensorTimer >= SensorIntervalSeconds)
	{
		SensorTimer = 0.0f;
		RefreshTargetMemory(NowSeconds);
	}
	if (World)
	{
		MemoryBank.ClearExpired(NowSeconds);
	}

	// Apply weather aggression multiplier to movement speed
	if (UDayNightCycleSystem* DayNight = GetDayNightCycle())
	{
		WeatherAggressionMultiplier = DayNight->GetMobAggressionMultiplier();
		ApplyEffectiveMoveSpeed();
	}

	AActor* Target = MemoryBank.GetActor(EMobMemoryType::TargetActor, NowSeconds);
	const float DistToTarget = Target ? FVector::Dist(GetActorLocation(), Target->GetActorLocation()) : MAX_FLT;

	if (AttackCooldownTimer > 0.0f)
	{
		AttackCooldownTimer -= DeltaTime;
	}

	TArray<FMobGoalCandidate> Candidates;
	BuildGoalCandidates(Target, DistToTarget, Candidates);
	const EMobAIState NextGoal = GoalScheduler.Evaluate(Candidates, DeltaTime);
	if (NextGoal != CurrentAIState)
	{
		CurrentAIState = NextGoal;
		HandleGoalChanged(NextGoal);
	}

	if (CurrentAIState != EMobAIState::Chase)
	{
		ClearNavigationPath();
	}

	switch (CurrentAIState)
	{
	case EMobAIState::Wander:
		ProcessWander(DeltaTime);
		break;

	case EMobAIState::Chase:
		if (Target)
		{
			ProcessChase(DeltaTime, Target);
		}
		break;

	case EMobAIState::Attack:
		if (Target)
		{
			ProcessAttack(DeltaTime, Target);
		}
		break;

	case EMobAIState::Flee:
		if (Target)
		{
			FleeFrom(Target);
		}
		break;

	case EMobAIState::Explode:
		if (Target)
		{
			ProcessExplosion(DeltaTime, Target);
		}
		break;

	case EMobAIState::Idle:
	default:
		break;
	}

	if (CurrentAIState != EMobAIState::Wander && !bWanderAvailable)
	{
		if (WanderTimer >= WanderCooldownSeconds)
		{
			bWanderAvailable = true;
		}
	}
}

void AMobCharacter::RefreshTargetMemory(const double NowSeconds)
{
	if (!IsAggressionAllowed())
	{
		MemoryBank.Clear(EMobMemoryType::TargetActor);
		MemoryBank.Clear(EMobMemoryType::LastSeenLocation);
		return;
	}

	AActor* Perceived = nullptr;
	if (const AMobAIController* AIC = Cast<AMobAIController>(GetController()))
	{
		Perceived = AIC->GetPerceivedTarget();
	}
	else
	{
		Perceived = FindClosestPlayer();
	}

	if (Perceived)
	{
		MemoryBank.SetTarget(
			Perceived,
			Perceived->GetActorLocation(),
			NowSeconds,
			TargetMemorySeconds);
	}
}

void AMobCharacter::BuildGoalCandidates(
	AActor* Target,
	const float DistanceToTarget,
	TArray<FMobGoalCandidate>& OutCandidates) const
{
	OutCandidates.Reset();
	OutCandidates.Add({EMobAIState::Idle, 0, true});

	if (Target)
	{
		OutCandidates.Add({EMobAIState::Chase, 50, true});

		if (MobDefinition.bIsRanged && DistanceToTarget < 400.0f)
		{
			OutCandidates.Add({EMobAIState::Flee, 90, true});
		}

		if (DistanceToTarget <= MobDefinition.AttackRange)
		{
			if (MobDefinition.bExplodes)
			{
				OutCandidates.Add({EMobAIState::Explode, 100, false});
			}
			else
			{
				OutCandidates.Add({EMobAIState::Attack, 80, true});
			}
		}
	}
	else if (bWanderAvailable || bWanderActive)
	{
		OutCandidates.Add({EMobAIState::Wander, 10, true});
	}
}

void AMobCharacter::HandleGoalChanged(const EMobAIState NewGoal)
{
	const bool bWasWandering = bWanderActive;
	bWanderActive = (NewGoal == EMobAIState::Wander);

	if (NewGoal == EMobAIState::Wander)
	{
		bWanderAvailable = false;
		WanderTimer = 0.0f;
		WanderDirection = FVector(
			FMath::FRandRange(-1.0f, 1.0f),
			FMath::FRandRange(-1.0f, 1.0f),
			0.0f).GetSafeNormal();
	}
	else
	{
		if (bWasWandering)
		{
			WanderTimer = 0.0f;
		}
		if (NewGoal == EMobAIState::Chase)
		{
			RepathTimer = 0.0f;
		}
	}
}

void AMobCharacter::ProcessWander(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AMobCharacter::ProcessWander);
	AddMovementInput(WanderDirection, 0.4f);

	if (GoalScheduler.GetTimeInGoal() >= WanderDurationSeconds)
	{
		bWanderActive = false;
		bWanderAvailable = false;
		WanderTimer = 0.0f;
	}
}

void AMobCharacter::ProcessChase(float DeltaTime, AActor* Target)
{
	if (!Target || !WorldGenerator.IsValid())
	{
		return;
	}

	const float BlockScale = WorldGenerator->BlockScale;
	const FVector TargetFoot = Target->GetActorLocation()
		- FVector(0.0f, 0.0f, Target->GetSimpleCollisionHalfHeight());
	const bool bTargetMoved = FVector::DistSquared2D(LastNavigationTarget, TargetFoot)
		> FMath::Square(2.0f * BlockScale);

	if (RepathTimer <= 0.0f || NavigationPath.Num() == 0 || bTargetMoved)
	{
		BuildNavigationPath(TargetFoot);
		RepathTimer = 0.45f;
	}

	if (FollowNavigationPath(DeltaTime))
	{
		return;
	}

	const FVector ToTarget = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	AddMovementInput(ToTarget, 1.0f);

	const FRotator LookRot = ToTarget.Rotation();
	SetActorRotation(FRotator(0.0f, LookRot.Yaw, 0.0f));

	// Direct fallback: hop the one-block obstacle the pathfinder could not route around.
	if (GetCharacterMovement() && !GetCharacterMovement()->IsFalling())
	{
		const FVector TraceStart = GetActorLocation() + FVector(0, 0, -40.0f);
		const FVector TraceEnd = TraceStart + ToTarget * 80.0f;

		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);

		if (GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Params))
		{
			Jump();
		}
	}
}

bool AMobCharacter::BuildNavigationPath(const FVector& TargetFootLocation)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AMobCharacter::BuildNavigationPath);
	ClearNavigationPath();
	if (!WorldGenerator.IsValid())
	{
		return false;
	}

	const float BlockScale = WorldGenerator->BlockScale;
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f;
	const FVector Feet = GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight);

	const int32 StartX = FMath::FloorToInt(Feet.X / BlockScale);
	const int32 StartY = FMath::FloorToInt(Feet.Y / BlockScale);
	const int32 StartZ = FMath::FloorToInt(Feet.Z / BlockScale);
	const int32 TargetX = FMath::FloorToInt(TargetFootLocation.X / BlockScale);
	const int32 TargetY = FMath::FloorToInt(TargetFootLocation.Y / BlockScale);
	const int32 TargetZ = FMath::FloorToInt(TargetFootLocation.Z / BlockScale);

	int32 StartFloorZ = 0;
	int32 TargetFloorZ = 0;
	if (!FindNavigationFloor(StartX, StartY, StartZ, StartFloorZ)
		|| !FindNavigationFloor(TargetX, TargetY, TargetZ, TargetFloorZ))
	{
		return false;
	}

	FVoxelPathRequest Request;
	Request.Start = FIntVector(StartX, StartY, StartFloorZ);
	Request.Target = FIntVector(TargetX, TargetY, TargetFloorZ);
	Request.MaxVisitedNodes = 256;
	Request.MaxPathCost = 96;
	Request.MaxSearchRadius = 48;
	Request.MaxFallDistance = 3;
	Request.MaxStepHeight = 1;
	Request.TargetReachRange = 1;

	const FVoxelPathResult Result = FVoxelPathfinder::FindPath(
		Request,
		[this](int32 X, int32 Y, int32 Z, uint8& OutBlockID)
		{
			return WorldGenerator->GetVoxelAt(X, Y, Z, OutBlockID);
		});

	if (Result.Nodes.IsEmpty())
	{
		return false;
	}

	NavigationPath = Result.Nodes;
	NavigationWaypointIndex = NavigationPath.Num() > 1 ? 1 : 0;
	LastNavigationTarget = TargetFootLocation;
	return true;
}

bool AMobCharacter::FollowNavigationPath(const float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AMobCharacter::FollowNavigationPath);
	if (!WorldGenerator.IsValid() || NavigationWaypointIndex >= NavigationPath.Num())
	{
		return false;
	}

	const float BlockScale = WorldGenerator->BlockScale;
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f;
	const int32 CurrentFloorZ = FMath::FloorToInt(
		(GetActorLocation().Z - HalfHeight) / BlockScale);
	const float ArrivalRadiusSquared = FMath::Square(0.35f * BlockScale);

	while (NavigationWaypointIndex < NavigationPath.Num())
	{
		const FIntVector& Node = NavigationPath[NavigationWaypointIndex];
		const FVector Waypoint(
			(static_cast<float>(Node.X) + 0.5f) * BlockScale,
			(static_cast<float>(Node.Y) + 0.5f) * BlockScale,
			(static_cast<float>(Node.Z) + 1.0f) * BlockScale);

		FVector Delta = Waypoint - GetActorLocation();
		Delta.Z = 0.0f;
		if (Delta.SizeSquared() <= ArrivalRadiusSquared)
		{
			++NavigationWaypointIndex;
			continue;
		}

		const FVector Direction = Delta.GetSafeNormal();
		AddMovementInput(Direction, 1.0f);
		SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));

		if (Node.Z > CurrentFloorZ && GetCharacterMovement() && !GetCharacterMovement()->IsFalling())
		{
			Jump();
		}

		UCharacterMovementComponent* MoveComp = GetCharacterMovement();
		if (MoveComp && !MoveComp->IsFalling() && MoveComp->Velocity.Size2D() < 10.0f)
		{
			StuckTimer += DeltaTime;
			if (StuckTimer > 0.8f)
			{
				ClearNavigationPath();
				RepathTimer = 0.0f;
			}
		}
		else
		{
			StuckTimer = 0.0f;
		}
		return true;
	}

	return false;
}

void AMobCharacter::ClearNavigationPath()
{
	NavigationPath.Reset();
	NavigationWaypointIndex = 0;
	StuckTimer = 0.0f;
}

bool AMobCharacter::FindNavigationFloor(
	const int32 VoxelX,
	const int32 VoxelY,
	const int32 VoxelZ,
	int32& OutFloorZ) const
{
	if (!WorldGenerator.IsValid())
	{
		return false;
	}

	for (int32 Z = VoxelZ + 1; Z >= VoxelZ - 3; --Z)
	{
		uint8 BlockID = 0;
		if (!WorldGenerator->GetVoxelAt(VoxelX, VoxelY, Z, BlockID))
		{
			continue;
		}
		if (!FVoxelPathfinder::IsWalkableFloor(BlockID))
		{
			continue;
		}
		if (FVoxelPathfinder::HasHeadroom(
			VoxelX,
			VoxelY,
			Z,
			[this](int32 X, int32 Y, int32 QueryZ, uint8& OutBlockID)
			{
				return WorldGenerator->GetVoxelAt(X, Y, QueryZ, OutBlockID);
			}))
		{
			OutFloorZ = Z;
			return true;
		}
	}
	return false;
}

void AMobCharacter::ProcessAttack(float DeltaTime, AActor* Target)
{
	if (!Target || !IsAggressionAllowed() || AttackCooldownTimer > 0.0f)
	{
		return;
	}

	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
	{
		Audio->PlayMobVocal(GetActorLocation(), MobType, true, false);
	}

	if (MobDefinition.bIsRanged)
	{
		// Skeleton ranged attack: spawn an arrow projectile toward the target.
		const FVector ToTarget = (Target->GetActorLocation() - GetActorLocation());
		const FVector Dir = ToTarget.GetSafeNormal();
		const FVector SpawnLoc = GetActorLocation() + Dir * 60.0f + FVector(0.0f, 0.0f, 60.0f);
		const FRotator SpawnRot = Dir.Rotation();

		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.Instigator = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AMobProjectile* Projectile = GetWorld()->SpawnActor<AMobProjectile>(
			AMobProjectile::StaticClass(), SpawnLoc, SpawnRot, SpawnParams);

		if (Projectile)
		{
			Projectile->Damage = MobDefinition.AttackDamage;
			if (Projectile->ProjectileMovement)
			{
				const float ProjectileSpeed = 2500.0f;
				Projectile->ProjectileMovement->InitialSpeed = ProjectileSpeed;
				Projectile->ProjectileMovement->MaxSpeed = ProjectileSpeed;
				Projectile->ProjectileMovement->Velocity = Dir * ProjectileSpeed;
			}
		}

		UE_LOG(LogTemp, Log, TEXT("Mob %s fired a projectile for %.1f damage"), *GetName(), MobDefinition.AttackDamage);
	}
	else
	{
		// Ground melee (Rock Elemental/Spider): damage at contact.
		UPlayerVitalSystem* PlayerVitals = Target->FindComponentByClass<UPlayerVitalSystem>();
		if (PlayerVitals)
		{
			FDamageContext Context(MobDefinition.AttackDamage, EDamageType::Melee, this);
			Context.Source = this;
			PlayerVitals->ApplyDamageContext(Context);

			if (PlayerVitals->bIsAlive)
			{
				if (ACharacter* TargetCharacter = Cast<ACharacter>(Target))
				{
					const FVector KnockDir = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
					TargetCharacter->LaunchCharacter(
						KnockDir * 350.0f + FVector(0.0f, 0.0f, 220.0f), false, false);
				}
			}

			// Spiders inject poison; poison cannot kill on its own.
			if (MobType == EMobType::Spider && PlayerVitals->bIsAlive)
			{
				PlayerVitals->ApplyPoison(4.0f, 1.0f);
			}
		}

		UE_LOG(LogTemp, Log, TEXT("Mob %s attacked player for %.1f damage"), *GetName(), MobDefinition.AttackDamage);
	}

	AttackCooldownTimer = MobDefinition.AttackCooldown;
}

void AMobCharacter::ProcessExplosion(float DeltaTime, AActor* Target)
{
	if (!bFuseActive)
	{
		bFuseActive = true;
		ExplosionFuseTimer = MobDefinition.ExplosionFuseTime;
	}

	// If target moves away, cancel fuse
	if (Target)
	{
		const float Dist = FVector::Dist(GetActorLocation(), Target->GetActorLocation());
		if (Dist > MobDefinition.AttackRange * 2.0f)
		{
			bFuseActive = false;
			CurrentAIState = EMobAIState::Chase;
			return;
		}
	}

	ExplosionFuseTimer -= DeltaTime;
	if (ExplosionFuseTimer <= 0.0f)
	{
		// EXPLODE: damage player and destroy nearby blocks
		if (Target)
		{
			UPlayerVitalSystem* PlayerVitals = Target->FindComponentByClass<UPlayerVitalSystem>();
			if (PlayerVitals)
			{
				const float Dist = FVector::Dist(GetActorLocation(), Target->GetActorLocation());
				const float DamageScale = FMath::Clamp(1.0f - (Dist / 500.0f), 0.1f, 1.0f);
				FDamageContext Context(43.0f * DamageScale, EDamageType::Explosion, this);
				Context.Source = this;
				PlayerVitals->ApplyDamageContext(Context);
			}
		}

		// Destroy blocks in radius (3 blocks)
		if (WorldGenerator.IsValid())
		{
			const float BlockScale = WorldGenerator->BlockScale;
			const int32 CenterX = FMath::FloorToInt(GetActorLocation().X / BlockScale);
			const int32 CenterY = FMath::FloorToInt(GetActorLocation().Y / BlockScale);
			const int32 CenterZ = FMath::FloorToInt(GetActorLocation().Z / BlockScale);
			const int32 Radius = 3;

			for (int32 Dx = -Radius; Dx <= Radius; ++Dx)
			{
				for (int32 Dy = -Radius; Dy <= Radius; ++Dy)
				{
					for (int32 Dz = -Radius; Dz <= Radius; ++Dz)
					{
						if (Dx * Dx + Dy * Dy + Dz * Dz <= Radius * Radius)
						{
							uint8 DroppedID = 0;
							WorldGenerator->BreakBlockAtVoxel(CenterX + Dx, CenterY + Dy, CenterZ + Dz, DroppedID);
						}
					}
				}
			}
		}

		UE_LOG(LogTemp, Log, TEXT("Mob %s EXPLODED!"), *GetName());

		// Creeper dies in explosion (no drops)
		bIsAlive = false;
		SpawnXPOrbs();
		Destroy();
	}
}

// ==================== STATE TREE / BEHAVIOR HELPERS (ADR-0009) ====================

void AMobCharacter::SetInvulnerable(const bool bNewInvulnerable)
{
	MobDefinition.bInvulnerable = bNewInvulnerable;
}

void AMobCharacter::ApplyMeshYawOffset()
{
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		FRotator Relative = MeshComponent->GetRelativeRotation();
		Relative.Yaw = MeshYawOffsetDegrees;
		MeshComponent->SetRelativeRotation(Relative);
	}
}

void AMobCharacter::ApplyMeshGroundOffset()
{
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		const float HalfHeight = GetCapsuleComponent()
			? GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
			: 90.0f;
		FVector RelativeLocation = MeshComponent->GetRelativeLocation();
		RelativeLocation.Z = -HalfHeight;
		MeshComponent->SetRelativeLocation(RelativeLocation);
	}
}

UAbilitySystemComponent* AMobCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AMobCharacter::InitializeAbilitySystem()
{
	if (bAbilitySystemInitialized || !AbilitySystemComponent)
	{
		return;
	}

	UAbilitySystemGlobals::Get().InitGlobalData();
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	if (AttributeSet)
	{
		AbilitySystemComponent->AddAttributeSetSubobject(AttributeSet.Get());
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
			UCharacterAttributeSet::GetHealthAttribute())
			.AddUObject(this, &AMobCharacter::OnHealthAttributeChanged);
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
			UCharacterAttributeSet::GetMoveSpeedAttribute())
			.AddUObject(this, &AMobCharacter::OnMoveSpeedAttributeChanged);
	}
	bAbilitySystemInitialized = true;
}

void AMobCharacter::InitializeGASAttributes()
{
	if (!AttributeSet)
	{
		return;
	}

	AttributeSet->InitializeAttributes(
		MobDefinition.MaxHealth,
		MobDefinition.MaxStamina,
		MobDefinition.Armor,
		MobDefinition.AttackDamage,
		MobDefinition.MoveSpeed);
	CurrentHealth = AttributeSet->GetHealth();
}

void AMobCharacter::OnHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	CurrentHealth = Data.NewValue;
	if (CurrentHealth <= 0.0f && bIsAlive)
	{
		HandleDeath(PendingDamageInstigator.Get(), PendingDamageType);
	}
}

void AMobCharacter::OnMoveSpeedAttributeChanged(const FOnAttributeChangeData&)
{
	ApplyEffectiveMoveSpeed();
}

void AMobCharacter::ApplyEffectiveMoveSpeed()
{
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		const float BaseSpeed = AttributeSet ? AttributeSet->GetMoveSpeed() : MobDefinition.MoveSpeed;
		MoveComp->MaxWalkSpeed = BaseSpeed * FMath::Max(0.0f, WeatherAggressionMultiplier);
	}
}

void AMobCharacter::SetHealthValue(const float NewHealth)
{
	if (bAbilitySystemInitialized && AttributeSet)
	{
		AttributeSet->SetHealth(FMath::Clamp(NewHealth, 0.0f, AttributeSet->GetMaxHealth()));
		CurrentHealth = AttributeSet->GetHealth();
	}
	else
	{
		CurrentHealth = FMath::Clamp(NewHealth, 0.0f, MobDefinition.MaxHealth);
	}
}

void AMobCharacter::StartPatrol()
{
	CurrentAIState = EMobAIState::Wander;
	bWanderActive = true;
	bWanderAvailable = false;
	WanderTimer = 0.0f;
	WanderDirection = FVector(FMath::FRandRange(-1.0f, 1.0f), FMath::FRandRange(-1.0f, 1.0f), 0.0f).GetSafeNormal();
}

void AMobCharacter::ChaseTarget(AActor* Target)
{
	if (!Target)
	{
		return;
	}

	const double NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	MemoryBank.SetTarget(Target, Target->GetActorLocation(), NowSeconds, TargetMemorySeconds);
	RepathTimer = 0.0f;
	CurrentAIState = EMobAIState::Chase;
	ProcessChase(0.1f, Target);
}

void AMobCharacter::PerformAttack(AActor* Target)
{
	ProcessAttack(0.0f, Target);
}

void AMobCharacter::FleeFrom(AActor* Threat)
{
	if (!Threat)
	{
		return;
	}
	const FVector Away = (GetActorLocation() - Threat->GetActorLocation()).GetSafeNormal2D();
	AddMovementInput(Away, 1.0f);
	SetActorRotation(FRotator(0.0f, Away.Rotation().Yaw, 0.0f));
	CurrentAIState = EMobAIState::Flee;
}

void AMobCharacter::StartFuse(AActor* Target)
{
	if (!MobDefinition.bExplodes)
	{
		return;
	}
	if (!bFuseActive)
	{
		bFuseActive = true;
		ExplosionFuseTimer = MobDefinition.ExplosionFuseTime;
	}
	if (Target)
	{
		const double NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		MemoryBank.SetTarget(Target, Target->GetActorLocation(), NowSeconds, TargetMemorySeconds);
	}
	CurrentAIState = EMobAIState::Explode;
}

void AMobCharacter::CancelFuse()
{
	bFuseActive = false;
	ExplosionFuseTimer = 0.0f;
	CurrentAIState = EMobAIState::Chase;
}

void AMobCharacter::UpdateFuse(float DeltaTime, AActor* Target)
{
	ProcessExplosion(DeltaTime, Target);
}

AActor* AMobCharacter::GetPerceptionTarget() const
{
	if (AMobAIController* AIC = Cast<AMobAIController>(GetController()))
	{
		return AIC->GetPerceivedTarget();
	}
	return CurrentTarget.Get();
}

// ==================== DEATH ====================

void AMobCharacter::HandleDeath(AActor* Killer, const EDamageType DamageType)
{
	if (!bIsAlive)
	{
		return;
	}
	bIsAlive = false;
	CurrentAIState = EMobAIState::Idle;

	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
	{
		Audio->PlayMobVocal(GetActorLocation(), MobType, false, true);
	}

	if (UWorld* World = GetWorld())
	{
		if (UDeathPipelineSubsystem* Deaths = World->GetSubsystem<UDeathPipelineSubsystem>())
		{
			Deaths->ReportDeath(FDeathEvent(
				this,
				Killer,
				DamageType,
				false,
				GetActorLocation(),
				World->GetTimeSeconds()));
		}
	}

	if (SunBurnHandle.IsValid() && AbilitySystemComponent)
	{
		AbilitySystemComponent->RemoveActiveGameplayEffect(SunBurnHandle);
		SunBurnHandle.Invalidate();
	}

	if (UWorld* World = GetWorld())
	{
		if (UEntityRecordSubsystem* Records = World->GetSubsystem<UEntityRecordSubsystem>())
		{
			Records->RemoveRecord(EntityId);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("Mob %s died. Killer: %s"), *GetName(), Killer ? *Killer->GetName() : TEXT("None"));

	SpawnDrops();
	SpawnXPOrbs();

	OnMobDied.Broadcast(this, Killer);

	// Destroy after short delay so any effects can play
	SetLifeSpan(0.1f);
}

void AMobCharacter::SpawnDrops()
{
	if (!WorldGenerator.IsValid())
	{
		return;
	}

	for (const FMobDropEntry& Drop : MobDefinition.Drops)
	{
		if (FMath::FRand() <= Drop.DropChance)
		{
			const int32 Count = FMath::RandRange(Drop.MinCount, Drop.MaxCount);
			if (Count > 0 && Drop.BlockID != 0)
			{
				FActorSpawnParameters SpawnParams;
				SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

				ABlockItemPickup* Pickup = GetWorld()->SpawnActor<ABlockItemPickup>(
					ABlockItemPickup::StaticClass(),
					GetActorLocation() + FVector(0, 0, 30.0f),
					FRotator::ZeroRotator,
					SpawnParams
				);

				if (Pickup)
				{
					Pickup->InitializePickup(Drop.BlockID, Count, WorldGenerator->TerrainMaterial);
				}
			}
		}
	}
}

void AMobCharacter::SpawnXPOrbs()
{
	if (MobDefinition.XPDrop <= 0)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Spawn 1-3 XP orbs dividing the total XP
	const int32 TotalXP = MobDefinition.XPDrop;
	const int32 OrbCount = FMath::Clamp(TotalXP / 2, 1, 4);
	const int32 XPPerOrb = FMath::Max(1, TotalXP / OrbCount);

	for (int32 i = 0; i < OrbCount; ++i)
	{
		const FVector SpawnLoc = GetActorLocation() + FVector(
			FMath::FRandRange(-20.0f, 20.0f),
			FMath::FRandRange(-20.0f, 20.0f),
			FMath::FRandRange(10.0f, 40.0f)
		);

		AXPOrbPickup* Orb = GetWorld()->SpawnActor<AXPOrbPickup>(
			AXPOrbPickup::StaticClass(),
			SpawnLoc,
			FRotator::ZeroRotator,
			SpawnParams
		);

		if (Orb)
		{
			Orb->InitializeXP(XPPerOrb);
		}
	}
}
