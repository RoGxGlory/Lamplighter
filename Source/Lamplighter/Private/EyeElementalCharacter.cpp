#include "EyeElementalCharacter.h"

#include "EyeElementalBeam.h"
#include "PlayerVitalSystem.h"

#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
	constexpr float TwoPi = 2.0f * PI;
}

AEyeElementalCharacter::AEyeElementalCharacter()
{
	// Smooth hover and orbiting stones genuinely need per-frame motion.
	PrimaryActorTick.bCanEverTick = true;
	MobType = EMobType::EyeElemental;

	// The custom behavior targets players directly; an AI controller's perception would
	// fight the laser state machine and clear CurrentTarget when its sight config lags.
	AIControllerClass = nullptr;
	AutoPossessAI = EAutoPossessAI::Disabled;

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(GetCapsuleComponent());

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EyeBody"));
	BodyMesh->SetupAttachment(VisualRoot);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetGenerateOverlapEvents(false);
	BodyMesh->SetCanEverAffectNavigation(false);
	BodyMesh->SetCastShadow(true);
	BodyMesh->SetRelativeRotation(FRotator(0.0f, MeshYawOffsetDegrees, 0.0f));

	for (int32 Index = 0; Index < 8; ++Index)
	{
		USceneComponent* Pivot = CreateDefaultSubobject<USceneComponent>(
			*FString::Printf(TEXT("StonePivot_%d"), Index));
		Pivot->SetupAttachment(VisualRoot);
		StonePivots.Add(Pivot);

		UStaticMeshComponent* Stone = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("OrbitStone_%d"), Index));
		Stone->SetupAttachment(Pivot);
		// The imported stone geometry is authored in ground space; offset it so its eye-center
		// point lands on the pivot, which then orbits it around the eye.
		Stone->SetRelativeLocation(FVector(0.0f, 0.0f, -EyeModelHeight));
		Stone->SetRelativeRotation(FRotator(0.0f, MeshYawOffsetDegrees, 0.0f));
		Stone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Stone->SetGenerateOverlapEvents(false);
		Stone->SetCanEverAffectNavigation(false);
		Stone->SetCastShadow(true);
		StoneMeshes.Add(Stone);
	}

	EyeLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("EyeLight"));
	EyeLight->SetupAttachment(VisualRoot);
	EyeLight->SetMobility(EComponentMobility::Movable);
	EyeLight->SetLightColor(EyeLightColor);
	EyeLight->SetIntensity(EyeLightIdleIntensity);
	EyeLight->SetAttenuationRadius(650.0f);
	EyeLight->SetCastShadows(false);

	// Full Fab RocketThrusterExhaustFX violet plume, used as the charge telegraph and
	// muzzle flash. The duplicate NS_EyeLaserBeam keeps every thruster/core emitter but
	// removes the stretched heat-haze/smoke that rendered as a dark cone.
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> ChargePlasmaSystem(
		TEXT("/Game/Characters/Mobs/Elementals/VFX/NS_EyeLaserBeam.NS_EyeLaserBeam"));
	ChargePlasma = CreateDefaultSubobject<UNiagaraComponent>(TEXT("ChargePlasma"));
	ChargePlasma->SetupAttachment(VisualRoot);
	ChargePlasma->SetAutoActivate(false);
	// The plume emits along -X; yaw it 180 so it fires along the actor's forward (+X).
	ChargePlasma->SetRelativeRotation(FRotator(0.0f, 180.0f, 0.0f));
	ChargePlasma->SetRelativeScale3D(FVector(0.01f));
	ChargePlasma->SetCastShadow(false);
	if (ChargePlasmaSystem.Succeeded())
	{
		ChargePlasma->SetAsset(ChargePlasmaSystem.Object);
	}

	BodyMeshAsset = TSoftObjectPtr<UStaticMesh>(
		FSoftObjectPath(TEXT("/Game/Characters/Mobs/Elementals/SM_EyeElemental.SM_EyeElemental")));

	static const TCHAR* StoneLetters = TEXT("ABCDEFGH");
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const FString Path = FString::Printf(
			TEXT("/Game/Characters/Mobs/Elementals/SM_EyeElemental_Stone_%c.SM_EyeElemental_Stone_%c"),
			StoneLetters[Index], StoneLetters[Index]);
		StoneMeshAssets.Add(TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Path)));
	}

	// Eight asynchronous orbit personalities: alternating directions, spread altitudes,
	// different bob frequencies and phases so the shell never moves as one rigid block.
	static const float Speeds[8] = { 14.0f, -19.0f, 10.0f, -23.0f, 17.0f, -12.0f, 21.0f, -16.0f };
	static const float Heights[8] = { 4.0f, -3.0f, 8.0f, -6.0f, 2.0f, -8.0f, 6.0f, -1.0f };
	static const float Phases[8] = { 0.0f, 1.1f, 2.3f, 3.4f, 4.2f, 5.3f, 0.7f, 2.9f };

	StoneOrbitSettings.SetNum(8);
	for (int32 Index = 0; Index < 8; ++Index)
	{
		FEyeStoneOrbitSettings& Settings = StoneOrbitSettings[Index];
		Settings.YawSpeedDegrees = Speeds[Index];
		Settings.HeightOffset = Heights[Index];
		Settings.PhaseOffset = Phases[Index];
		Settings.BobAmplitude = 4.0f + static_cast<float>(Index % 3) * 1.5f;
		Settings.BobFrequency = 0.32f + 0.06f * static_cast<float>(Index);
		Settings.TiltAmplitudeDegrees = 3.0f + static_cast<float>(Index % 4) * 1.1f;
		Settings.TiltFrequency = 0.22f + 0.035f * static_cast<float>(Index);
	}

	BeamClass = AEyeElementalBeam::StaticClass();

	// The inherited skeletal mesh is unused; keep it as an invisible rig carrier.
	if (USkeletalMeshComponent* SkeletalMesh = GetMesh())
	{
		SkeletalMesh->SetVisibility(false, true);
		SkeletalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkeletalMesh->SetCastShadow(false);
	}

	ApplyVisualOffsets();
}

void AEyeElementalCharacter::BeginPlay()
{
	Super::BeginPlay();

	LoadVisualAssets();
	ApplyVisualOffsets();

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->SetMovementMode(MOVE_Flying);
		MoveComp->GravityScale = 0.0f;
		MoveComp->MaxFlySpeed = MobDefinition.MoveSpeed;
		MoveComp->BrakingDecelerationFlying = 900.0f;
		MoveComp->bOrientRotationToMovement = false;
		MoveComp->bUseControllerDesiredRotation = false;
	}

	SetEyeLightIntensity(EyeLightIdleIntensity);
}

void AEyeElementalCharacter::InitializeMob(EMobType InType, AWorldGenerator* InWorldGen)
{
	Super::InitializeMob(InType, InWorldGen);

	// Custom behavior owns movement, hover and attacks; the generic scheduler is skipped.
	MobDefinition.bUseCustomBehavior = true;

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCapsuleHalfHeight(90.0f);
		Capsule->SetCapsuleRadius(45.0f);
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->SetMovementMode(MOVE_Flying);
		MoveComp->GravityScale = 0.0f;
		MoveComp->MaxFlySpeed = MobDefinition.MoveSpeed;
		MoveComp->bOrientRotationToMovement = false;
	}

	ApplyVisualOffsets();
}

void AEyeElementalCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopFiring();
	SetChargePlasmaActive(false);
	Super::EndPlay(EndPlayReason);
}

void AEyeElementalCharacter::LoadVisualAssets()
{
	if (BodyMesh && BodyMesh->GetStaticMesh() == nullptr && !BodyMeshAsset.IsNull())
	{
		if (UStaticMesh* LoadedBody = BodyMeshAsset.LoadSynchronous())
		{
			BodyMesh->SetStaticMesh(LoadedBody);
		}
	}

	for (int32 Index = 0; Index < StoneMeshes.Num() && Index < StoneMeshAssets.Num(); ++Index)
	{
		if (StoneMeshes[Index] && StoneMeshes[Index]->GetStaticMesh() == nullptr)
		{
			if (UStaticMesh* LoadedStone = StoneMeshAssets[Index].LoadSynchronous())
			{
				StoneMeshes[Index]->SetStaticMesh(LoadedStone);
			}
		}
	}
}

void AEyeElementalCharacter::ApplyVisualOffsets()
{
	if (!VisualRoot || !BodyMesh)
	{
		return;
	}

	const float HalfHeight = GetCapsuleComponent()
		? GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 90.0f;

	const float BodyZ = -HalfHeight + HoverBodyHeight;
	BodyMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BodyZ));
	BodyMesh->SetRelativeRotation(FRotator(0.0f, MeshYawOffsetDegrees, 0.0f));

	const float EyeZ = BodyZ + EyeModelHeight;
	if (EyeLight)
	{
		EyeLight->SetRelativeLocation(FVector(0.0f, 0.0f, EyeZ));
	}
	if (ChargePlasma)
	{
		// Start at the eyeball surface, not at its center: the authored plume is short and
		// would otherwise be hidden inside the opaque eye mesh.
		ChargePlasma->SetRelativeLocation(FVector(EyeForwardOffset, 0.0f, EyeZ));
	}

	for (int32 Index = 0; Index < StonePivots.Num(); ++Index)
	{
		const float HeightOffset = StoneOrbitSettings.IsValidIndex(Index)
			? StoneOrbitSettings[Index].HeightOffset
			: 0.0f;
		StonePivots[Index]->SetRelativeLocation(FVector(0.0f, 0.0f, EyeZ + HeightOffset));
		StonePivots[Index]->SetRelativeRotation(FRotator::ZeroRotator);
	}

	for (UStaticMeshComponent* Stone : StoneMeshes)
	{
		if (Stone)
		{
			Stone->SetRelativeLocation(FVector(0.0f, 0.0f, -EyeModelHeight));
			Stone->SetRelativeRotation(FRotator(0.0f, MeshYawOffsetDegrees, 0.0f));
		}
	}
}

void AEyeElementalCharacter::Tick(const float DeltaSeconds)
{
	// Deliberately no Super::Tick: the base per-frame path only handles sunlight burning
	// and the generic state machine, both of which this mob replaces.
	if (!bIsAlive)
	{
		return;
	}

	OrbitTime += DeltaSeconds;
	UpdateHover(DeltaSeconds);
	UpdateStoneOrbit(DeltaSeconds);

	if (!HasAuthority())
	{
		return;
	}

	UpdateCombat(DeltaSeconds);
}

FRotator AEyeElementalCharacter::ComputeStoneOrbitRotation(
	const float TimeSeconds,
	const FEyeStoneOrbitSettings& Settings)
{
	const float TiltArgument = TwoPi * Settings.TiltFrequency * TimeSeconds + Settings.PhaseOffset;
	FRotator Rotation(
		Settings.TiltAmplitudeDegrees * FMath::Sin(TiltArgument),
		Settings.YawSpeedDegrees * TimeSeconds,
		Settings.TiltAmplitudeDegrees * FMath::Cos(TiltArgument));
	return Rotation;
}

float AEyeElementalCharacter::ComputeStoneBobOffset(
	const float TimeSeconds,
	const FEyeStoneOrbitSettings& Settings)
{
	const float BobArgument = TwoPi * Settings.BobFrequency * TimeSeconds + Settings.PhaseOffset;
	return Settings.BobAmplitude * FMath::Sin(BobArgument);
}

void AEyeElementalCharacter::UpdateHover(const float DeltaSeconds)
{
	if (!VisualRoot)
	{
		return;
	}

	const float Bob = HoverBobAmplitude * FMath::Sin(TwoPi * HoverBobFrequency * OrbitTime);
	const float SwayX = 2.5f * FMath::Sin(OrbitTime * 0.63f);
	const float SwayY = 2.0f * FMath::Cos(OrbitTime * 0.47f);
	VisualRoot->SetRelativeLocation(FVector(SwayX, SwayY, Bob));

	float Scale = 1.0f;
	if (AttackState == EEyeElementalAttackState::Charging)
	{
		const float Alpha = FMath::Clamp(StateTime / FMath::Max(ChargeSeconds, KINDA_SMALL_NUMBER), 0.0f, 1.0f);
		Scale += 0.025f * Alpha * (0.6f + 0.4f * FMath::Sin(OrbitTime * 34.0f));
	}
	else if (AttackState == EEyeElementalAttackState::Firing)
	{
		Scale += 0.018f;
	}
	VisualRoot->SetRelativeScale3D(FVector(Scale));
}

void AEyeElementalCharacter::UpdateStoneOrbit(const float DeltaSeconds)
{
	for (int32 Index = 0; Index < StonePivots.Num(); ++Index)
	{
		if (!StonePivots[Index] || !StoneOrbitSettings.IsValidIndex(Index))
		{
			continue;
		}

		const FEyeStoneOrbitSettings& Settings = StoneOrbitSettings[Index];
		const FRotator Rotation = ComputeStoneOrbitRotation(OrbitTime, Settings);
		const float Bob = ComputeStoneBobOffset(OrbitTime, Settings);

		const float HalfHeight = GetCapsuleComponent()
			? GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
			: 90.0f;
		const float EyeZ = -HalfHeight + HoverBodyHeight + EyeModelHeight;

		StonePivots[Index]->SetRelativeLocation(
			FVector(0.0f, 0.0f, EyeZ + Settings.HeightOffset + Bob));
		StonePivots[Index]->SetRelativeRotation(Rotation);
	}
}

void AEyeElementalCharacter::UpdateCombat(const float DeltaSeconds)
{
	CooldownRemaining = FMath::Max(0.0f, CooldownRemaining - DeltaSeconds);

	TargetScanRemaining -= DeltaSeconds;
	if (TargetScanRemaining <= 0.0f)
	{
		TargetScanRemaining = 0.2f;
		AcquireTarget();
	}

	AActor* Target = CurrentTarget.Get();
	if (Target && !IsValid(Target))
	{
		CurrentTarget = nullptr;
		Target = nullptr;
	}

	if (Target)
	{
		if (CanSeeTarget(Target))
		{
			TargetMemoryRemaining = TargetMemorySeconds;
		}
		else
		{
			TargetMemoryRemaining -= DeltaSeconds;
			if (TargetMemoryRemaining <= 0.0f)
			{
				CurrentTarget = nullptr;
				Target = nullptr;
			}
		}
	}

	UpdateMovement(DeltaSeconds, Target);

	switch (AttackState)
	{
	case EEyeElementalAttackState::Idle:
		SetChargePlasmaActive(false);
		SetEyeLightIntensity(EyeLightIdleIntensity);
		if (Target && CooldownRemaining <= 0.0f && IsTargetInRange(Target) && CanSeeTarget(Target))
		{
			StartCharging();
		}
		break;

	case EEyeElementalAttackState::Charging:
	{
		StateTime += DeltaSeconds;
		const float Alpha = FMath::Clamp(StateTime / FMath::Max(ChargeSeconds, KINDA_SMALL_NUMBER), 0.0f, 1.0f);
		SetEyeLightIntensity(FMath::Lerp(EyeLightIdleIntensity, EyeLightChargeIntensity, Alpha * Alpha));
		UpdateChargePlasma(Alpha);

		if (!Target || !CanSeeTarget(Target))
		{
			// Lost the shot during the telegraph; punish the miss with a short recovery.
			SetChargePlasmaActive(false);
			AttackState = EEyeElementalAttackState::Recovery;
			StateTime = 0.0f;
			CooldownRemaining = 1.2f;
			break;
		}

		FaceTarget(Target, DeltaSeconds, AimTurnRateDegreesPerSecond);
		if (StateTime >= ChargeSeconds)
		{
			StartFiring();
		}
		break;
	}

	case EEyeElementalAttackState::Firing:
		StateTime += DeltaSeconds;
		SetEyeLightIntensity(EyeLightChargeIntensity * 1.15f);
		// The beam actor's own stretched plume now covers the shot from the eye to the hit.
		SetChargePlasmaActive(false);
		if (Target)
		{
			FaceTarget(Target, DeltaSeconds, AimTurnRateDegreesPerSecond);
		}
		TickFiring(DeltaSeconds);
		if (!Target || StateTime >= FireSeconds)
		{
			StopFiring();
		}
		break;

	case EEyeElementalAttackState::Recovery:
		SetChargePlasmaActive(false);
		StateTime += DeltaSeconds;
		SetEyeLightIntensity(FMath::Lerp(
			EyeLightChargeIntensity,
			EyeLightIdleIntensity,
			FMath::Clamp(StateTime / 0.35f, 0.0f, 1.0f)));
		if (StateTime >= 0.35f)
		{
			AttackState = EEyeElementalAttackState::Idle;
			StateTime = 0.0f;
		}
		break;
	}
}

void AEyeElementalCharacter::UpdateMovement(const float DeltaSeconds, AActor* Target)
{
	if (!Target)
	{
		// Idle scan: a slow look-around instead of a frozen statue.
		if (GetVelocity().SizeSquared2D() < 1.0f)
		{
			AddActorWorldRotation(FRotator(0.0f, 8.0f * DeltaSeconds, 0.0f));
		}
		return;
	}

	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const float Distance = ToTarget.Size2D();
	const FVector Direction = ToTarget.GetSafeNormal2D();

	if (Distance > KeepDistanceMax)
	{
		AddMovementInput(Direction, 1.0f);
	}
	else if (Distance < KeepDistanceMin)
	{
		AddMovementInput(-Direction, 1.0f);
	}
	else
	{
		// Slow lateral drift keeps the silhouette alive without breaking the laser aim.
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal();
		AddMovementInput(Side, FMath::Sin(OrbitTime * 0.7f) * 0.6f);
	}

	if (AttackState == EEyeElementalAttackState::Idle || AttackState == EEyeElementalAttackState::Recovery)
	{
		FaceTarget(Target, DeltaSeconds, TurnRateDegreesPerSecond);
	}
}

void AEyeElementalCharacter::AcquireTarget()
{
	if (!HasAuthority())
	{
		return;
	}

	AActor* Existing = CurrentTarget.Get();
	if (IsValid(Existing) && CanSeeTarget(Existing) && IsTargetInRange(Existing))
	{
		TargetMemoryRemaining = TargetMemorySeconds;
		return;
	}

	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (!PlayerPawn)
	{
		return;
	}

	const float Distance = FVector::Dist(GetActorLocation(), PlayerPawn->GetActorLocation());
	if (Distance <= MobDefinition.DetectionRange && CanSeeTarget(PlayerPawn))
	{
		CurrentTarget = PlayerPawn;
		TargetMemoryRemaining = TargetMemorySeconds;
	}
}

bool AEyeElementalCharacter::CanSeeTarget(const AActor* Target) const
{
	if (!Target || !GetWorld())
	{
		return false;
	}

	const FVector Start = GetEyeSocketLocation(Target);
	const FVector End = GetTargetAimLocation(Target);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EyeElementalLineOfSight), false, this);
	if (ActiveBeam)
	{
		Params.AddIgnoredActor(ActiveBeam);
	}

	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	return !bHit || Hit.GetActor() == Target;
}

bool AEyeElementalCharacter::IsTargetInRange(const AActor* Target) const
{
	if (!Target)
	{
		return false;
	}
	const float Distance = FVector::Dist(GetActorLocation(), Target->GetActorLocation());
	return Distance <= LaserRange && Distance <= MobDefinition.DetectionRange;
}

void AEyeElementalCharacter::FaceTarget(
	const AActor* Target,
	const float DeltaSeconds,
	const float TurnRateDegrees)
{
	if (!Target)
	{
		return;
	}

	const FVector Flat = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (Flat.IsNearlyZero())
	{
		return;
	}

	const FRotator Desired(0.0f, Flat.Rotation().Yaw, 0.0f);
	SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Desired, DeltaSeconds, TurnRateDegrees));
}

FVector AEyeElementalCharacter::GetEyeSocketLocation(const AActor* Target) const
{
	const FVector EyeCenter = EyeLight
		? EyeLight->GetComponentLocation()
		: GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);

	FVector Direction = GetActorForwardVector();
	if (Target)
	{
		const FVector ToTarget = (GetTargetAimLocation(Target) - EyeCenter).GetSafeNormal();
		if (!ToTarget.IsNearlyZero())
		{
			Direction = ToTarget;
		}
	}

	return EyeCenter + Direction * EyeForwardOffset;
}

FVector AEyeElementalCharacter::GetTargetAimLocation(const AActor* Target)
{
	return Target ? Target->GetActorLocation() + FVector(0.0f, 0.0f, 30.0f) : FVector::ZeroVector;
}

FVector AEyeElementalCharacter::TraceBeam(const AActor* Target) const
{
	if (!Target || !GetWorld())
	{
		return FVector::ZeroVector;
	}

	const FVector Start = GetEyeSocketLocation(Target);
	const FVector Aim = GetTargetAimLocation(Target);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EyeElementalBeamTrace), false, this);
	if (ActiveBeam)
	{
		Params.AddIgnoredActor(ActiveBeam);
	}

	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Aim, ECC_Visibility, Params))
	{
		return Hit.ImpactPoint;
	}
	return Aim;
}

void AEyeElementalCharacter::StartCharging()
{
	AttackState = EEyeElementalAttackState::Charging;
	StateTime = 0.0f;
}

void AEyeElementalCharacter::StartFiring()
{
	AttackState = EEyeElementalAttackState::Firing;
	StateTime = 0.0f;
	DamageTickRemaining = 0.0f;

	AActor* Target = CurrentTarget.Get();
	if (!ActiveBeam && GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.Instigator = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		UClass* BeamClassToSpawn = BeamClass ? BeamClass.Get() : AEyeElementalBeam::StaticClass();
		const FVector SpawnLocation = Target ? GetEyeSocketLocation(Target) : GetActorLocation();
		ActiveBeam = GetWorld()->SpawnActor<AEyeElementalBeam>(
			BeamClassToSpawn, SpawnLocation, GetActorRotation(), SpawnParams);
	}

	if (ActiveBeam && Target)
	{
		ActiveBeam->SetBeamSegment(
			GetEyeSocketLocation(Target),
			TraceBeam(Target),
			BeamCoreRadius,
			BeamGlowRadius);
		ActiveBeam->SetBeamActive(true);
	}
}

void AEyeElementalCharacter::StopFiring()
{
	if (ActiveBeam)
	{
		ActiveBeam->SetBeamActive(false);
		ActiveBeam->Destroy();
		ActiveBeam = nullptr;
	}

	if (AttackState == EEyeElementalAttackState::Firing)
	{
		AttackState = EEyeElementalAttackState::Recovery;
		StateTime = 0.0f;
		CooldownRemaining = RecoverySeconds;
	}

	SetEyeLightIntensity(EyeLightIdleIntensity);
	SetChargePlasmaActive(false);
}

void AEyeElementalCharacter::TickFiring(const float DeltaSeconds)
{
	AActor* Target = CurrentTarget.Get();
	if (!Target || !ActiveBeam)
	{
		return;
	}

	const FVector Start = GetEyeSocketLocation(Target);
	const FVector End = TraceBeam(Target);
	ActiveBeam->SetBeamSegment(Start, End, BeamCoreRadius, BeamGlowRadius);

	DamageTickRemaining -= DeltaSeconds;
	if (DamageTickRemaining > 0.0f)
	{
		return;
	}
	DamageTickRemaining = DamageInterval;

	if (!CanSeeTarget(Target) || !IsTargetInRange(Target))
	{
		return;
	}

	if (UPlayerVitalSystem* PlayerVitals = Target->FindComponentByClass<UPlayerVitalSystem>())
	{
		FDamageContext Context(MobDefinition.AttackDamage, EDamageType::Magic, this);
		Context.Source = this;
		PlayerVitals->ApplyDamageContext(Context);
	}
}

void AEyeElementalCharacter::SetEyeLightIntensity(const float Intensity)
{
	if (EyeLight)
	{
		EyeLight->SetIntensity(FMath::Max(0.0f, Intensity));
	}
}

void AEyeElementalCharacter::SetChargePlasmaActive(const bool bActive)
{
	if (!ChargePlasma || bChargePlasmaActive == bActive)
	{
		return;
	}

	if (bActive)
	{
		ChargePlasma->Activate(true);
	}
	else
	{
		ChargePlasma->Deactivate();
	}
	bChargePlasmaActive = bActive;
}

void AEyeElementalCharacter::UpdateChargePlasma(const float ChargeAlpha)
{
	// The exhaust plume is heavy: start it early enough to read as a charge telegraph.
	if (ChargeAlpha < 0.2f)
	{
		SetChargePlasmaActive(false);
		return;
	}

	SetChargePlasmaActive(true);
	const float Ramp = FMath::Clamp((ChargeAlpha - 0.2f) / 0.8f, 0.0f, 1.0f);
	const float PlasmaScale = FMath::Lerp(0.35f, 0.7f, Ramp);
	if (ChargePlasma)
	{
		ChargePlasma->SetRelativeScale3D(FVector(PlasmaScale));
	}
}
