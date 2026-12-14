#include "AI/WeepingAngelComponent.h"

#include "Audio/GameplayAudioSubsystem.h"
#include "AI/WeepingAngelRules.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DayNightCycleSystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GAS/CharacterAttributeSet.h"
#include "Kismet/GameplayStatics.h"
#include "MobCharacter.h"
#include "PlayerVitalSystem.h"
#include "World/VoxelLightQuery.h"
#include "WorldGenerator.h"

namespace
{
	constexpr float AngelTickInterval = 0.05f;

	TSoftObjectPtr<UStaticMesh> AngelMesh(const TCHAR* Path)
	{
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Path));
	}
}

UWeepingAngelComponent::UWeepingAngelComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = AngelTickInterval;

	IdlePoses = {
		AngelMesh(TEXT("/Game/Characters/WeepingAngel/Meshes/SM_WeepingAngel_Idle.SM_WeepingAngel_Idle")),
		AngelMesh(TEXT("/Game/Characters/WeepingAngel/Meshes/SM_WeepingAngel_HandsOnFace.SM_WeepingAngel_HandsOnFace")),
		AngelMesh(TEXT("/Game/Characters/WeepingAngel/Meshes/SM_WeepingAngel_HeadTurned.SM_WeepingAngel_HeadTurned"))
	};
	StalkPoses = {
		AngelMesh(TEXT("/Game/Characters/WeepingAngel/Meshes/SM_WeepingAngel_MidStride.SM_WeepingAngel_MidStride")),
		AngelMesh(TEXT("/Game/Characters/WeepingAngel/Meshes/SM_WeepingAngel_Point.SM_WeepingAngel_Point"))
	};
	AttackPoses = {
		AngelMesh(TEXT("/Game/Characters/WeepingAngel/Meshes/SM_WeepingAngel_Attack.SM_WeepingAngel_Attack")),
		AngelMesh(TEXT("/Game/Characters/WeepingAngel/Meshes/SM_WeepingAngel_Crouched.SM_WeepingAngel_Crouched"))
	};
}

void UWeepingAngelComponent::BeginPlay()
{
	Super::BeginPlay();
	OwnerMob = Cast<AMobCharacter>(GetOwner());
	EnsureWorldReferences();
}

void UWeepingAngelComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (WorldGenerator.IsValid() && bNoiseBound)
	{
		WorldGenerator->OnNoiseEmitted.RemoveDynamic(this, &UWeepingAngelComponent::OnWorldNoise);
		bNoiseBound = false;
	}
	Super::EndPlay(EndPlayReason);
}

void UWeepingAngelComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	EnsureWorldReferences();
	if (!OwnerMob.IsValid() || !OwnerMob->bIsAlive)
	{
		return;
	}

	// Dormant in chunks that are not entity-ticking. The record/activation layer will extend
	// this to unloaded chunks; Actor simulation already stops here.
	if (WorldGenerator.IsValid()
		&& !WorldGenerator->IsWorldLocationEntityTicking(OwnerMob->GetActorLocation()))
	{
		SetState(EAngelState::Dormant);
		StopAngel();
		return;
	}

	UpdateObservation(DeltaTime);
	bDark = IsInDarkness();
	UpdateState(DeltaTime);
}

bool UWeepingAngelComponent::IsObserved() const
{
	return bObservationLatched || bExternalObserved;
}

void UWeepingAngelComponent::SetExternallyObserved(const bool bObserved)
{
	bExternalObserved = bObserved;
	if (!bObserved)
	{
		ObservationSeconds = 0.0f;
		bObservationLatched = false;
	}
}

void UWeepingAngelComponent::NotifyNoise(const FVector& Origin, const float Loudness)
{
	if (!OwnerMob.IsValid() || !OwnerMob->bIsAlive || IsObserved() || !WorldGenerator.IsValid())
	{
		return;
	}

	const int32 SolidBlocks = CountSolidBlocksBetween(OwnerMob->GetActorLocation(), Origin);
	const int32 EffectiveRadius = AngelRules::EffectiveNoiseRadius(Loudness, SolidBlocks, HearingWallPenalty);
	const float DistanceBlocks = FVector::Dist(OwnerMob->GetActorLocation(), Origin) / FMath::Max(CachedBlockScale, 1.0f);
	if (EffectiveRadius <= 0 || DistanceBlocks > static_cast<float>(EffectiveRadius))
	{
		return;
	}

	InvestigationLocation = Origin;
	bHasInvestigation = true;
	bActivated = true;
	SetState(EAngelState::Investigate);
}

void UWeepingAngelComponent::OnWorldNoise(FVector Location, float Loudness)
{
	NotifyNoise(Location, Loudness);
}

void UWeepingAngelComponent::EnsureWorldReferences()
{
	if (!OwnerMob.IsValid())
	{
		OwnerMob = Cast<AMobCharacter>(GetOwner());
	}
	if (!OwnerMob.IsValid())
	{
		return;
	}

	if (!WorldGenerator.IsValid() && OwnerMob->WorldGenerator.IsValid())
	{
		WorldGenerator = OwnerMob->WorldGenerator;
	}

	if (WorldGenerator.IsValid())
	{
		CachedBlockScale = FMath::Max(WorldGenerator->BlockScale, 1.0f);

		// DayNight can legitimately be unresolved on the first pass (the component may begin
		// playing before the mob has received its world generator). Re-resolve it every pass
		// while it is missing; otherwise IsInDarkness() would stay false forever and the Angel
		// would never leave Statue at night.
		if (!DayNight.IsValid())
		{
			DayNight = WorldGenerator->FindComponentByClass<UDayNightCycleSystem>();
		}
	}

	if (WorldGenerator.IsValid() && !bNoiseBound)
	{
		WorldGenerator->OnNoiseEmitted.AddDynamic(this, &UWeepingAngelComponent::OnWorldNoise);
		bNoiseBound = true;
	}

	if (!PoseMesh.IsValid())
	{
		PoseMesh = OwnerMob->FindComponentByClass<UStaticMeshComponent>();
		if (PoseMesh.IsValid())
		{
			PoseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			PoseMesh->SetGenerateOverlapEvents(false);
			PoseMesh->SetCastShadow(true);
			PoseMesh->SetMobility(EComponentMobility::Movable);
			ApplyPose();
		}
	}
}

void UWeepingAngelComponent::UpdateObservation(const float DeltaTime)
{
	bool bObservedNow = false;
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FVector ViewLocation = FVector::ZeroVector;
			FRotator ViewRotation = FRotator::ZeroRotator;
			PC->GetPlayerViewPoint(ViewLocation, ViewRotation);

			const FVector OwnerLocation = OwnerMob->GetActorLocation();
			const float HalfHeight = OwnerMob->GetSimpleCollisionHalfHeight();
			const FVector TargetPoints[] = {
				OwnerLocation + FVector(0.0f, 0.0f, HalfHeight * 0.55f),
				OwnerLocation + FVector(0.0f, 0.0f, HalfHeight * 0.15f)
			};
			const float RangeUnits = PlayerObserveRangeBlocks * CachedBlockScale;

			for (const FVector& TargetPoint : TargetPoints)
			{
				if (!AngelRules::IsWithinObservationCone(
					ViewLocation,
					ViewRotation.Vector(),
					TargetPoint,
					PlayerFOVHalfAngle,
					RangeUnits))
				{
					continue;
				}

				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(AngelObservation), true, OwnerMob.Get());
				const bool bHit = World->LineTraceSingleByChannel(
					Hit,
					ViewLocation,
					TargetPoint,
					ECC_Visibility,
					Params);
				if (!bHit || Hit.GetActor() == OwnerMob.Get())
				{
					bObservedNow = true;
					break;
				}
			}
		}
	}

	if (bObservedNow)
	{
		ObservationSeconds += DeltaTime;
	}
	else
	{
		ObservationSeconds = 0.0f;
	}

	bObservationLatched = bExternalObserved
		|| AngelRules::IsObservationLatched(ObservationSeconds, ObservationLatchTime);
}

void UWeepingAngelComponent::UpdateState(const float DeltaTime)
{
	if (!OwnerMob.IsValid())
	{
		return;
	}

	if (IsObserved())
	{
		SetState(EAngelState::Statue);
		StopAngel();
		return;
	}

	if (!bDark)
	{
		SetState(EAngelState::Statue);
		StopAngel();
		return;
	}

	APawn* Player = GetPlayerPawn();
	if (!bActivated)
	{
		const bool bPlayerClose = Player
			&& FVector::Dist(OwnerMob->GetActorLocation(), Player->GetActorLocation())
				<= ActivationRadiusBlocks * CachedBlockScale;
		if (!bPlayerClose && !bHasInvestigation)
		{
			SetState(EAngelState::Dormant);
			StopAngel();
			return;
		}
		bActivated = true;
	}

	if (Player)
	{
		const FVector PlayerTarget = Player->GetActorLocation();
		const float Distance = FVector::Dist(OwnerMob->GetActorLocation(), PlayerTarget);
		if (AngelRules::IsContactKill(Distance, AttackRangeBlocks * CachedBlockScale))
		{
			SetState(EAngelState::Attack);
			StopAngel();
			KillPlayer(Player);
			return;
		}

		if (HasLineOfSightTo(PlayerTarget + FVector(0.0f, 0.0f, Player->GetSimpleCollisionHalfHeight() * 0.5f)))
		{
			SetState(EAngelState::Stalk);
			BreachTimer = 0.0f;
			MoveToward(PlayerTarget, DeltaTime);
			return;
		}

		SetState(EAngelState::Breach);
		StopAngel();
		TryBreach(DeltaTime);
		return;
	}

	if (bHasInvestigation)
	{
		const float Distance = FVector::Dist(OwnerMob->GetActorLocation(), InvestigationLocation);
		if (Distance <= 1.5f * CachedBlockScale)
		{
			bHasInvestigation = false;
			SearchTimer = InvestigateLinger;
			SetState(EAngelState::Search);
			StopAngel();
			return;
		}

		SetState(EAngelState::Investigate);
		MoveToward(InvestigationLocation, DeltaTime);
		return;
	}

	if (State == EAngelState::Search)
	{
		SearchTimer -= DeltaTime;
		StopAngel();
		if (SearchTimer <= 0.0f)
		{
			SetState(EAngelState::Dormant);
		}
		return;
	}

	SetState(EAngelState::Dormant);
	StopAngel();
}

void UWeepingAngelComponent::SetState(const EAngelState NewState)
{
	if (State == NewState)
	{
		return;
	}

	State = NewState;
	if (bLogStateChanges)
	{
		UE_LOG(LogTemp, Log, TEXT("WeepingAngel %s -> %s"),
			OwnerMob.IsValid() ? *OwnerMob->GetName() : TEXT("?"),
			*StaticEnum<EAngelState>()->GetNameStringByValue(static_cast<int64>(State)));
	}
	ApplyPose();
}

void UWeepingAngelComponent::ApplyPose()
{
	if (!PoseMesh.IsValid() || !OwnerMob.IsValid())
	{
		return;
	}

	switch (State)
	{
	case EAngelState::Attack:
		SetPoseFrom(AttackPoses);
		break;
	case EAngelState::Stalk:
	case EAngelState::Investigate:
	case EAngelState::Breach:
		SetPoseFrom(StalkPoses);
		break;
	case EAngelState::Dormant:
	case EAngelState::Statue:
	case EAngelState::Search:
	default:
		SetPoseFrom(IdlePoses);
		break;
	}
}

void UWeepingAngelComponent::SetPoseFrom(const TArray<TSoftObjectPtr<UStaticMesh>>& Poses)
{
	if (Poses.IsEmpty() || !PoseMesh.IsValid())
	{
		return;
	}

	const int32 Index = static_cast<int32>(OwnerMob->GetUniqueID() % static_cast<uint32>(Poses.Num()));
	if (UStaticMesh* Mesh = Poses[Index].LoadSynchronous())
	{
		if (PoseMesh->GetStaticMesh() != Mesh)
		{
			PoseMesh->SetStaticMesh(Mesh);
		}
	}
}

void UWeepingAngelComponent::StopAngel()
{
	if (OwnerMob.IsValid())
	{
		if (UCharacterMovementComponent* MoveComp = OwnerMob->GetCharacterMovement())
		{
			MoveComp->StopMovementImmediately();
		}
	}
}

void UWeepingAngelComponent::MoveToward(const FVector& Target, const float DeltaTime)
{
	if (!OwnerMob.IsValid())
	{
		return;
	}

	FVector Direction = Target - OwnerMob->GetActorLocation();
	Direction.Z = 0.0f;
	if (Direction.IsNearlyZero())
	{
		return;
	}
	Direction.Normalize();

	UCharacterMovementComponent* MoveComp = OwnerMob->GetCharacterMovement();
	if (MoveComp)
	{
		// Keep the Angel's speed in GAS so weather and effects compose with it.
		if (UCharacterAttributeSet* Attributes = OwnerMob->GetCharacterAttributeSet())
		{
			Attributes->SetMoveSpeed(AngelSpeed);
		}
		else
		{
			MoveComp->MaxWalkSpeed = AngelSpeed;
		}
		MoveComp->bRunPhysicsWithNoController = true;
		if (!MoveComp->IsFalling())
		{
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(AngelStep), false, OwnerMob.Get());
			const FVector Start = OwnerMob->GetActorLocation() - FVector(0.0f, 0.0f, 40.0f);
			if (OwnerMob->GetWorld()->LineTraceSingleByChannel(
				Hit,
				Start,
				Start + Direction * 90.0f,
				ECC_WorldStatic,
				Params))
			{
				OwnerMob->Jump();
			}
		}
	}

	OwnerMob->AddMovementInput(Direction, 1.0f);
	OwnerMob->SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));
}

bool UWeepingAngelComponent::HasLineOfSightTo(const FVector& Target) const
{
	if (!OwnerMob.IsValid() || !OwnerMob->GetWorld())
	{
		return false;
	}

	const FVector Start = OwnerMob->GetActorLocation()
		+ FVector(0.0f, 0.0f, OwnerMob->GetSimpleCollisionHalfHeight() * 0.5f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AngelSight), true, OwnerMob.Get());

	// The trace ends inside the player capsule. Ignore the player so the endpoint itself is not
	// reported as a blocker; any other blocking hit before the target means the Angel cannot see.
	if (APawn* Player = GetPlayerPawn())
	{
		Params.AddIgnoredActor(Player);
	}

	const bool bHit = OwnerMob->GetWorld()->LineTraceSingleByChannel(
		Hit,
		Start,
		Target,
		ECC_Visibility,
		Params);
	return !bHit;
}

bool UWeepingAngelComponent::TryBreach(const float DeltaTime)
{
	if (!OwnerMob.IsValid() || !WorldGenerator.IsValid())
	{
		return false;
	}

	BreachTimer += DeltaTime;
	if (BreachTimer < BlockBreakInterval)
	{
		return false;
	}

	APawn* Player = GetPlayerPawn();
	const FVector Target = Player
		? Player->GetActorLocation()
		: InvestigationLocation;

	const FVector Start = OwnerMob->GetActorLocation()
		+ FVector(0.0f, 0.0f, OwnerMob->GetSimpleCollisionHalfHeight() * 0.5f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AngelBreach), true, OwnerMob.Get());
	if (!OwnerMob->GetWorld()->LineTraceSingleByChannel(
		Hit,
		Start,
		Target,
		ECC_WorldStatic,
		Params))
	{
		return false;
	}

	if (Hit.Distance > 4.0f * CachedBlockScale)
	{
		return false;
	}

	const FVector BreakLocation = Hit.Location - Hit.ImpactNormal * (0.5f * CachedBlockScale);
	const int32 VoxelX = FMath::FloorToInt(BreakLocation.X / CachedBlockScale);
	const int32 VoxelY = FMath::FloorToInt(BreakLocation.Y / CachedBlockScale);
	const int32 VoxelZ = FMath::FloorToInt(BreakLocation.Z / CachedBlockScale);

	uint8 BlockID = 0;
	if (!WorldGenerator->GetVoxelAt(VoxelX, VoxelY, VoxelZ, BlockID)
		|| BlockID == 0
		|| BlockID == static_cast<uint8>(EBlockType::Bedrock))
	{
		return false;
	}

	uint8 DroppedID = 0;
	const bool bBroken = WorldGenerator->BreakBlockAtVoxel(VoxelX, VoxelY, VoxelZ, DroppedID);
	if (bBroken)
	{
		if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		{
			Audio->PlayAngelGrind(Hit.Location);
		}
		BreachTimer = 0.0f;
		UE_LOG(LogTemp, Log, TEXT("WeepingAngel %s breached block (%d, %d, %d)"),
			*OwnerMob->GetName(), VoxelX, VoxelY, VoxelZ);
	}
	return bBroken;
}

int32 UWeepingAngelComponent::CountSolidBlocksBetween(const FVector& From, const FVector& To) const
{
	if (!WorldGenerator.IsValid())
	{
		return 0;
	}

	const float Scale = FMath::Max(CachedBlockScale, 1.0f);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist(From, To) / Scale));
	TSet<FIntVector> SolidVoxels;
	for (int32 Index = 1; Index < Steps; ++Index)
	{
		const FVector Point = FMath::Lerp(From, To, static_cast<float>(Index) / static_cast<float>(Steps));
		const FIntVector Voxel = FIntVector(
			FMath::FloorToInt(Point.X / Scale),
			FMath::FloorToInt(Point.Y / Scale),
			FMath::FloorToInt(Point.Z / Scale));
		uint8 BlockID = 0;
		if (WorldGenerator->GetVoxelAt(Voxel.X, Voxel.Y, Voxel.Z, BlockID)
			&& BlockID != 0
			&& !FBlockHelpers::IsNonSolidBlock(BlockID))
		{
			SolidVoxels.Add(Voxel);
		}
	}
	return SolidVoxels.Num();
}

bool UWeepingAngelComponent::IsInDarkness() const
{
	if (!WorldGenerator.IsValid() || !OwnerMob.IsValid())
	{
		return false;
	}

	const FVector Location = OwnerMob->GetActorLocation();
	const FIntVector Voxel(
		FMath::FloorToInt(Location.X / CachedBlockScale),
		FMath::FloorToInt(Location.Y / CachedBlockScale),
		FMath::FloorToInt(Location.Z / CachedBlockScale));
	const int32 Light = VoxelLightQuery::CalculateLightLevel(
		WorldGenerator.Get(),
		DayNight.Get(),
		Voxel,
		TorchLightRadius);
	return Light < AngelLightThreshold;
}

APawn* UWeepingAngelComponent::GetPlayerPawn() const
{
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			return PC->GetPawn();
		}
	}
	return nullptr;
}

void UWeepingAngelComponent::KillPlayer(APawn* Player)
{
	if (!Player)
	{
		return;
	}

	if (UPlayerVitalSystem* Vitals = Player->FindComponentByClass<UPlayerVitalSystem>())
	{
		Vitals->Kill();
	}
	else
	{
		UGameplayStatics::ApplyDamage(Player, 99999.0f, nullptr, OwnerMob.Get(), nullptr);
	}
}
