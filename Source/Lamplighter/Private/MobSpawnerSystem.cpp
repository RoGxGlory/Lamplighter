#include "MobSpawnerSystem.h"
#include "MobCharacter.h"
#include "WorldGenerator.h"
#include "DayNightCycleSystem.h"
#include "EngineUtils.h"
#include "World/VoxelLightQuery.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Simulation/WorldSimulationSubsystem.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
	FMobSpawnCategorySettings MakeDefaultMonsterSettings()
	{
		FMobSpawnCategorySettings Settings;
		Settings.Category = EMobSpawnCategory::Monster;
		Settings.MaxMobs = 20;
		Settings.LocalCap = 12;
		Settings.LocalCapRadiusBlocks = 64.0f;
		Settings.SpawnAttemptsPerCycle = 6;
		Settings.GroupSizeMin = 1;
		Settings.GroupSizeMax = 1;
		Settings.MinLightLevel = 0;
		Settings.MaxLightLevel = 6;
		Settings.TypeWeights = {
			{EMobType::RockElemental, 40.0f},
			{EMobType::EyeElemental, 25.0f},
			{EMobType::Spider, 20.0f},
			{EMobType::Creeper, 15.0f}
		};
		return Settings;
	}
}

UMobSpawnerSystem::UMobSpawnerSystem()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.5f; // 2 Hz
	CategorySettings.Add(MakeDefaultMonsterSettings());
}

void UMobSpawnerSystem::BeginPlay()
{
	Super::BeginPlay();

	WorldGenerator = Cast<AWorldGenerator>(GetOwner());
	if (WorldGenerator.IsValid())
	{
		DayNightCycle = WorldGenerator->FindComponentByClass<UDayNightCycleSystem>();
	}

	if (CategorySettings.IsEmpty())
	{
		CategorySettings.Add(MakeDefaultMonsterSettings());
	}

	if (bSoloSpawnDistribution)
	{
		// Existing maps may serialize the old 1-4 group settings; force the solo distribution
		// at runtime so the world is not made of identical packs.
		for (FMobSpawnCategorySettings& Settings : CategorySettings)
		{
			Settings.GroupSizeMin = 1;
			Settings.GroupSizeMax = 1;
			Settings.SpawnAttemptsPerCycle = FMath::Max(Settings.SpawnAttemptsPerCycle, 6);
		}
	}

	const auto EnsureMobClass = [this](const EMobType Type, const TCHAR* ClassPath)
	{
		if (MobClasses.Contains(Type) && MobClasses[Type])
		{
			return;
		}
		if (UClass* LoadedClass = StaticLoadClass(AMobCharacter::StaticClass(), nullptr, ClassPath))
		{
			MobClasses.Add(Type, LoadedClass);
		}
	};
	EnsureMobClass(EMobType::RockElemental, TEXT("/Game/Blueprints/Mobs/BP_Mob_RockElemental.BP_Mob_RockElemental_C"));
	EnsureMobClass(EMobType::EyeElemental, TEXT("/Game/Blueprints/Mobs/BP_Mob_EyeElemental.BP_Mob_EyeElemental_C"));
	EnsureMobClass(EMobType::Spider, TEXT("/Game/Blueprints/Mobs/BP_Mob_Spider.BP_Mob_Spider_C"));
	EnsureMobClass(EMobType::Creeper, TEXT("/Game/Blueprints/Mobs/BP_Mob_Creeper.BP_Mob_Creeper_C"));
	EnsureMobClass(EMobType::WeepingAngel, TEXT("/Game/Blueprints/Mobs/BP_WeepingAngel.BP_WeepingAngel_C"));
}

void UMobSpawnerSystem::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(UMobSpawnerSystem::TickComponent);
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (UWorld* World = GetWorld())
	{
		if (UWorldSimulationSubsystem* Simulation = World->GetSubsystem<UWorldSimulationSubsystem>())
		{
			Simulation->RecordLegacyExecution(ELegacySimulationProbe::MobSpawner);
		}
	}

	if (!bSpawningEnabled || !WorldGenerator.IsValid() || !WorldGenerator->IsWorldLoadComplete())
	{
		// Never spawn while the world is still generating or meshing around the player.
		return;
	}

	CleanupMobs();

	ControllerCheckTimer += DeltaTime;
	if (ControllerCheckTimer >= 2.0f)
	{
		ControllerCheckTimer = 0.0f;
		EnsureMobControllers();
	}

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->GetPawn())
	{
		return;
	}

	const FVector PlayerLoc = PC->GetPawn()->GetActorLocation();
	ProcessDespawn(PlayerLoc);

	SpawnTimer += DeltaTime;
	if (SpawnTimer >= SpawnInterval)
	{
		SpawnTimer = 0.0f;
		ProcessSpawnCycle();
	}
}

// ==================== SPAWN CYCLE ====================

void UMobSpawnerSystem::ProcessSpawnCycle()
{
	if (!WorldGenerator.IsValid())
	{
		return;
	}

	const FMobSpawnCategorySettings* Settings = FindSpawnSettings(ActiveSpawnCategory);
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!Settings || !PC || !PC->GetPawn() || ActiveMobs.Num() >= MaxMobCap)
	{
		return;
	}

	const FVector PlayerLoc = PC->GetPawn()->GetActorLocation();
	const float SpawnMultiplier = DayNightCycle.IsValid()
		? DayNightCycle->GetMobSpawnRateMultiplier()
		: 1.0f;

	FSimulationTick SimulationTick = 0;
	if (UWorldSimulationSubsystem* Simulation = GetWorld()->GetSubsystem<UWorldSimulationSubsystem>())
	{
		SimulationTick = Simulation->GetCurrentTick();
	}
	SpawnRandom.Initialize(
		WorldGenerator->WorldSeed,
		SimulationTick,
		SpawnCycleIndex++,
		/*PlayerIndex=*/0);

	const int32 Attempts = FMath::Clamp(
		FMath::RoundToInt(Settings->SpawnAttemptsPerCycle * SpawnMultiplier),
		0,
		32);
	int32 CategoryCount = GetActiveMobCountInCategory(
		ActiveSpawnCategory,
		FVector::ZeroVector,
		TNumericLimits<float>::Max());
	int32 LocalCount = GetActiveMobCountInCategory(
		ActiveSpawnCategory,
		PlayerLoc,
		Settings->LocalCapRadiusBlocks);

	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		if (!MobSpawnLimits::CanSpawnAnother(
			ActiveMobs.Num(), CategoryCount, LocalCount, MaxMobCap, *Settings))
		{
			break;
		}

		FVector Anchor;
		if (!FindValidSpawnPosition(PlayerLoc, *Settings, Anchor))
		{
			continue;
		}

		const EMobType Type = PickMobTypeForCategory(*Settings);
		const int32 GroupSize = SpawnRandom.PickGroupSize(*Settings);
		for (int32 Member = 0; Member < GroupSize; ++Member)
		{
			if (!MobSpawnLimits::CanSpawnAnother(
				ActiveMobs.Num(), CategoryCount, LocalCount, MaxMobCap, *Settings))
			{
				break;
			}

			FVector SpawnPos = Anchor;
			if (Member > 0)
			{
				if (bSoloSpawnDistribution)
				{
					// Independent positions around the player, not a clump around the anchor.
					if (!FindValidSpawnPosition(PlayerLoc, *Settings, SpawnPos))
					{
						continue;
					}
				}
				else if (!FindSpawnPositionNear(Anchor, *Settings, SpawnPos))
				{
					continue;
				}
			}

			AMobCharacter* Mob = nullptr;
			const TSubclassOf<AMobCharacter> MobClass = MobClasses.FindRef(Type);
			if (MobClass)
			{
				Mob = SpawnMobWithYaw(
					MobClass,
					SpawnPos,
					SpawnRandom.PickYawDegrees(),
					Type);
			}
			else
			{
				UE_LOG(LogTemp, Warning,
					TEXT("MobSpawner: no visible Blueprint class for %s; skipping spawn."),
					*StaticEnum<EMobType>()->GetDisplayNameTextByValue(static_cast<int64>(Type)).ToString());
			}

			if (Mob)
			{
				ActiveMobs.Add(Mob);
				++CategoryCount;
				++LocalCount;
			}
		}
	}
}

AMobCharacter* UMobSpawnerSystem::SpawnMob(TSubclassOf<AMobCharacter> MobClass, const FVector& Location)
{
	return SpawnMobWithYaw(MobClass, Location, FMath::FRandRange(0.0f, 360.0f));
}

AMobCharacter* UMobSpawnerSystem::SpawnMobWithYaw(
	TSubclassOf<AMobCharacter> MobClass,
	const FVector& Location,
	const float YawDegrees,
	TOptional<EMobType> TypeOverride)
{
	if (!MobClass)
	{
		MobClass = AMobCharacter::StaticClass();
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	AMobCharacter* Mob = World->SpawnActor<AMobCharacter>(
		MobClass,
		Location,
		FRotator(0.0f, YawDegrees, 0.0f),
		SpawnParams
	);

	if (Mob && WorldGenerator.IsValid())
	{
		const EMobType Type = TypeOverride.Get(Mob->MobType);
		Mob->InitializeMob(Type, WorldGenerator.Get());

		// InitializeMob can resize the capsule (spider/angel). Snap the final capsule onto the
		// real floor and reject the spawn if the spot is embedded in geometry.
		if (!PlaceMobOnFloor(Mob, Location))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("MobSpawner: no safe floor under %s at %s; aborting the spawn."),
				*Mob->GetName(), *Location.ToString());
			Mob->Destroy();
			return nullptr;
		}

		// AutoPossessAI=PlacedInWorld does not cover runtime spawns. Give normal mobs an AI
		// controller so perception, wandering and chase work; the Angel and the Eye drive
		// themselves from their native components.
		if (Type != EMobType::WeepingAngel && Type != EMobType::EyeElemental && !Mob->GetController())
		{
			Mob->SpawnDefaultController();
		}

		UE_LOG(LogTemp, Log, TEXT("MobSpawner: Spawned %s at %s"),
			*Mob->GetName(), *Location.ToString());
	}

	return Mob;
}

AMobCharacter* UMobSpawnerSystem::SpawnMobByType(EMobType MobType, const FVector& Location)
{
	// Legacy fallback: spawn base class and initialize by type (pre-Blueprint path).
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	AMobCharacter* Mob = GetWorld()->SpawnActor<AMobCharacter>(
		AMobCharacter::StaticClass(),
		Location,
		FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f),
		SpawnParams
	);

	if (Mob && WorldGenerator.IsValid())
	{
		Mob->InitializeMob(MobType, WorldGenerator.Get());

		if (!PlaceMobOnFloor(Mob, Location))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("MobSpawner: no safe floor under %s at %s; aborting the spawn."),
				*Mob->GetName(), *Location.ToString());
			Mob->Destroy();
			return nullptr;
		}

		if (MobType != EMobType::WeepingAngel && !Mob->GetController())
		{
			Mob->SpawnDefaultController();
		}

		UE_LOG(LogTemp, Log, TEXT("MobSpawner: Spawned (legacy) %s at %s"),
			*StaticEnum<EMobType>()->GetDisplayNameTextByValue(static_cast<int64>(MobType)).ToString(),
			*Location.ToString());
	}

	return Mob;
}

// ==================== CLEANUP & DESPAWN ====================

void UMobSpawnerSystem::CleanupMobs()
{
	ActiveMobs.RemoveAll([](const TWeakObjectPtr<AMobCharacter>& MobPtr)
	{
		return !MobPtr.IsValid() || !MobPtr->bIsAlive;
	});
}

void UMobSpawnerSystem::EnsureMobControllers()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// ActiveMobs only tracks spawner-owned mobs. Level-placed and POI-spawned mobs bypass that
	// list, so scan the world; two RockElementals and several creepers/spiders had no controller.
	for (TActorIterator<AMobCharacter> It(World); It; ++It)
	{
		AMobCharacter* Mob = *It;
		if (!IsValid(Mob)
			|| !Mob->bIsAlive
			|| Mob->MobDefinition.bUseCustomBehavior
			|| Mob->GetController())
		{
			continue;
		}

		// Custom-behavior mobs (Angel/Eye) drive themselves. Everything else needs an AI
		// controller for perception and chase; movement alone would still work but be blind.
		Mob->SpawnDefaultController();
		if (!Mob->GetController())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("MobSpawner: %s still has no controller after SpawnDefaultController."),
				*Mob->GetName());
		}
	}
}

bool UMobSpawnerSystem::PlaceMobOnFloor(AMobCharacter* Mob, const FVector& RequestedLocation) const
{
	UWorld* World = GetWorld();
	if (!World || !Mob || !WorldGenerator.IsValid())
	{
		return false;
	}

	const UCapsuleComponent* Capsule = Mob->GetCapsuleComponent();
	if (!Capsule)
	{
		return false;
	}

	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float BlockScale = WorldGenerator->BlockScale;

	FCollisionQueryParams Params(FName(TEXT("MobSpawnPlacement")), false, Mob);
	const FVector TraceStart(RequestedLocation.X, RequestedLocation.Y, RequestedLocation.Z + 400.0f);
	const FVector TraceEnd(RequestedLocation.X, RequestedLocation.Y, RequestedLocation.Z - 600.0f);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, Params))
	{
		return false;
	}

	FVector StandLocation(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z + HalfHeight + 2.0f);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	for (int32 Step = 0; Step < 8; ++Step)
	{
		if (!World->OverlapBlockingTestByChannel(
			StandLocation, FQuat::Identity, ECC_Pawn, Shape, Params))
		{
			break;
		}
		StandLocation.Z += BlockScale;
	}

	if (World->OverlapBlockingTestByChannel(StandLocation, FQuat::Identity, ECC_Pawn, Shape, Params))
	{
		return false;
	}

	Mob->SetActorLocation(StandLocation, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Movement = Mob->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->SetMovementMode(MOVE_Walking);
	}
	return true;
}

void UMobSpawnerSystem::ProcessDespawn(const FVector& PlayerLocation)
{
	for (int32 i = ActiveMobs.Num() - 1; i >= 0; --i)
	{
		if (!ActiveMobs[i].IsValid())
		{
			ActiveMobs.RemoveAt(i);
			continue;
		}

		if (ActiveMobs[i]->GetActorLocation().Z < -100.0f)
		{
			// Safety net: a mob below the bedrock plane escaped collision. Remove it instead
			// of letting it fall forever.
			UE_LOG(LogTemp, Warning,
				TEXT("MobSpawner: %s fell below the world; removing it."),
				*ActiveMobs[i]->GetName());
			ActiveMobs[i]->Destroy();
			ActiveMobs.RemoveAt(i);
			continue;
		}

		const float Dist = FVector::Dist(PlayerLocation, ActiveMobs[i]->GetActorLocation());
		if (Dist > DespawnDistance)
		{
			UE_LOG(LogTemp, Log, TEXT("MobSpawner: Despawning %s (distance: %.0f)"),
				*ActiveMobs[i]->GetName(), Dist);
			ActiveMobs[i]->Destroy();
			ActiveMobs.RemoveAt(i);
		}
	}
}

// ==================== SPAWN POSITION FINDING ====================

const FMobSpawnCategorySettings* UMobSpawnerSystem::FindSpawnSettings(
	const EMobSpawnCategory Category) const
{
	for (const FMobSpawnCategorySettings& Settings : CategorySettings)
	{
		if (Settings.Category == Category)
		{
			return &Settings;
		}
	}
	return nullptr;
}

int32 UMobSpawnerSystem::GetActiveMobCountInCategory(
	const EMobSpawnCategory Category,
	const FVector& Center,
	const float RadiusBlocks) const
{
	const float BlockScale = WorldGenerator.IsValid() ? WorldGenerator->BlockScale : 100.0f;
	const float RadiusUnits = FMath::Max(RadiusBlocks, 0.0f) * BlockScale;
	const float RadiusSquared = RadiusUnits * RadiusUnits;

	int32 Count = 0;
	for (const TWeakObjectPtr<AMobCharacter>& MobPtr : ActiveMobs)
	{
		const AMobCharacter* Mob = MobPtr.Get();
		if (!Mob || !Mob->bIsAlive || Mob->MobDefinition.SpawnCategory != Category)
		{
			continue;
		}

		if (RadiusBlocks > 0.0f
			&& FVector::DistSquared2D(Mob->GetActorLocation(), Center) > RadiusSquared)
		{
			continue;
		}
		++Count;
	}
	return Count;
}

bool UMobSpawnerSystem::IsSpawnableFloorBlock(const uint8 BlockID)
{
	switch (static_cast<EBlockType>(BlockID))
	{
	case EBlockType::Air:
	case EBlockType::Leaves:
	case EBlockType::Torch:
	case EBlockType::Glass:
	case EBlockType::Fence:
	case EBlockType::Fence_Door:
	case EBlockType::Door:
	case EBlockType::Bedrock:
	case EBlockType::Water:
		return false;
	default:
		return true;
	}
}

bool UMobSpawnerSystem::FindValidSpawnPosition(
	const FVector& PlayerLocation,
	const FMobSpawnCategorySettings& Settings,
	FVector& OutSpawnPosition)
{
	if (!WorldGenerator.IsValid())
	{
		return false;
	}

	const float BlockScale = WorldGenerator->BlockScale;
	const float MinDistanceSquared = FMath::Square(MinSpawnDistance);
	const float MaxDistanceSquared = FMath::Square(MaxSpawnDistance);

	for (int32 Attempt = 0; Attempt < 10; ++Attempt)
	{
		const float Angle = SpawnRandom.PickAngleRadians();
		const float Distance = SpawnRandom.PickDistance(MinSpawnDistance, MaxSpawnDistance);
		const float SpawnX = PlayerLocation.X + FMath::Cos(Angle) * Distance;
		const float SpawnY = PlayerLocation.Y + FMath::Sin(Angle) * Distance;

		const int32 VoxelX = FMath::FloorToInt(SpawnX / BlockScale);
		const int32 VoxelY = FMath::FloorToInt(SpawnY / BlockScale);
		if (!ResolveSpawnColumn(VoxelX, VoxelY, Settings, OutSpawnPosition))
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared2D(PlayerLocation, OutSpawnPosition);
		if (DistanceSquared >= MinDistanceSquared && DistanceSquared <= MaxDistanceSquared)
		{
			return true;
		}
	}
	return false;
}

bool UMobSpawnerSystem::FindSpawnPositionNear(
	const FVector& Anchor,
	const FMobSpawnCategorySettings& Settings,
	FVector& OutSpawnPosition)
{
	if (!WorldGenerator.IsValid())
	{
		return false;
	}

	const float BlockScale = WorldGenerator->BlockScale;
	const int32 BaseX = FMath::FloorToInt(Anchor.X / BlockScale);
	const int32 BaseY = FMath::FloorToInt(Anchor.Y / BlockScale);
	const float MaxJitterDistanceSquared = FMath::Square(4.0f * BlockScale);

	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const int32 VoxelX = BaseX + SpawnRandom.PickJitter(2);
		const int32 VoxelY = BaseY + SpawnRandom.PickJitter(2);
		if (!ResolveSpawnColumn(VoxelX, VoxelY, Settings, OutSpawnPosition))
		{
			continue;
		}
		if (FVector::DistSquared2D(Anchor, OutSpawnPosition) <= MaxJitterDistanceSquared)
		{
			return true;
		}
	}
	return false;
}

bool UMobSpawnerSystem::FindSpawnSurfaceZ(
	const int32 VoxelX,
	const int32 VoxelY,
	int32& OutSurfaceZ) const
{
	if (!WorldGenerator.IsValid())
	{
		return false;
	}

	const int32 HeightMapZ = WorldGenerator->GetHeightAtVoxel(VoxelX, VoxelY);
	if (HeightMapZ < 0)
	{
		// The column is not streamed; never spawn from predicted terrain.
		return false;
	}

	for (int32 Z = FMath::Min(HeightMapZ, WorldGenerator->ChunkHeight - 1); Z >= 0; --Z)
	{
		uint8 BlockID = 0;
		if (!WorldGenerator->GetVoxelAt(VoxelX, VoxelY, Z, BlockID))
		{
			// The column is not streamed; never spawn from predicted terrain.
			return false;
		}
		if (BlockID == 0 || !IsSpawnableFloorBlock(BlockID))
		{
			continue;
		}

		uint8 Above1 = 0;
		uint8 Above2 = 0;
		if (WorldGenerator->GetVoxelAt(VoxelX, VoxelY, Z + 1, Above1)
			&& WorldGenerator->GetVoxelAt(VoxelX, VoxelY, Z + 2, Above2)
			&& Above1 == 0
			&& Above2 == 0)
		{
			OutSurfaceZ = Z;
			return true;
		}
	}
	return false;
}

bool UMobSpawnerSystem::ResolveSpawnColumn(
	const int32 VoxelX,
	const int32 VoxelY,
	const FMobSpawnCategorySettings& Settings,
	FVector& OutSpawnPosition) const
{
	int32 SurfaceZ = 0;
	if (!FindSpawnSurfaceZ(VoxelX, VoxelY, SurfaceZ))
	{
		return false;
	}

	// A column without a real surface can scan down to bedrock (Z=0) and spawn mobs at the
	// bottom of the world. Require the scanned height to be close to the generated terrain.
	const int32 PredictedHeight = WorldGenerator->GetPredictedTerrainHeight(VoxelX, VoxelY);
	if (FMath::Abs(SurfaceZ - PredictedHeight) > 24)
	{
		return false;
	}

	const FIntVector SpawnVoxel(VoxelX, VoxelY, SurfaceZ + 1);
	const int32 LightLevel = CalculateLightLevel(SpawnVoxel);
	if (LightLevel < Settings.MinLightLevel || LightLevel > Settings.MaxLightLevel)
	{
		return false;
	}

	const float BlockScale = WorldGenerator->BlockScale;
	const float SurfaceTopZ = (static_cast<float>(SurfaceZ) + 1.0f) * BlockScale;
	const float SpawnX = (static_cast<float>(VoxelX) + 0.5f) * BlockScale;
	const float SpawnY = (static_cast<float>(VoxelY) + 0.5f) * BlockScale;
	OutSpawnPosition = FVector(SpawnX, SpawnY, SurfaceTopZ + 92.0f);

	// The CollisionActive ticket says the chunk *should* have collision, not that the
	// procedural mesh has finished building it. Require an actual floor hit, otherwise the
	// mob spawns in the air and falls through the world.
	UWorld* World = WorldGenerator->GetWorld();
	if (!World)
	{
		return false;
	}

	FCollisionQueryParams FloorParams(FName(TEXT("MobSpawnFloorTrace")), false);
	for (const TWeakObjectPtr<AMobCharacter>& ActiveMob : ActiveMobs)
	{
		if (AMobCharacter* Mob = ActiveMob.Get())
		{
			FloorParams.AddIgnoredActor(Mob);
		}
	}

	FHitResult FloorHit;
	const FVector TraceStart(SpawnX, SpawnY, SurfaceTopZ + 50.0f);
	const FVector TraceEnd(SpawnX, SpawnY, SurfaceTopZ - 50.0f);
	if (!World->LineTraceSingleByChannel(
		FloorHit, TraceStart, TraceEnd, ECC_WorldStatic, FloorParams))
	{
		return false;
	}

	if (FMath::Abs(FloorHit.ImpactPoint.Z - SurfaceTopZ) > 60.0f)
	{
		return false;
	}

	OutSpawnPosition.Z = FloorHit.ImpactPoint.Z + 92.0f;

	// Spawn only where both entity simulation and collision are active.
	const FChunkCoord SpawnChunk = WorldGenerator->WorldLocationToChunkCoord(OutSpawnPosition);
	const EChunkDomainFlags Domains = WorldGenerator->GetChunkDomains(SpawnChunk);
	return EnumHasAnyFlags(Domains, EChunkDomainFlags::EntityTicking)
		&& EnumHasAnyFlags(Domains, EChunkDomainFlags::CollisionActive);
}

bool UMobSpawnerSystem::IsValidSpawnSurface(int32 VoxelX, int32 VoxelY, int32 VoxelZ) const
{
	if (!WorldGenerator.IsValid())
	{
		return false;
	}

	uint8 SurfaceBlock = 0;
	if (!WorldGenerator->GetVoxelAt(VoxelX, VoxelY, VoxelZ, SurfaceBlock)
		|| SurfaceBlock == 0
		|| !IsSpawnableFloorBlock(SurfaceBlock))
	{
		return false;
	}

	uint8 Above1 = 0;
	uint8 Above2 = 0;
	if (!WorldGenerator->GetVoxelAt(VoxelX, VoxelY, VoxelZ + 1, Above1)
		|| !WorldGenerator->GetVoxelAt(VoxelX, VoxelY, VoxelZ + 2, Above2))
	{
		return false;
	}
	return Above1 == 0 && Above2 == 0;
}

bool UMobSpawnerSystem::HasNearbyTorch(int32 VoxelX, int32 VoxelY, int32 VoxelZ) const
{
	return WorldGenerator.IsValid()
		&& VoxelLightQuery::HasNearbyTorch(
			WorldGenerator.Get(),
			FIntVector(VoxelX, VoxelY, VoxelZ),
			TorchLightRadius);
}

int32 UMobSpawnerSystem::CalculateLightLevel(const FIntVector& VoxelPos) const
{
	if (!WorldGenerator.IsValid())
	{
		return 15;
	}

	return VoxelLightQuery::CalculateLightLevel(
		WorldGenerator.Get(),
		WorldGenerator->FindComponentByClass<UDayNightCycleSystem>(),
		VoxelPos,
		TorchLightRadius);
}

EMobType UMobSpawnerSystem::PickMobTypeForCategory(const FMobSpawnCategorySettings& Settings)
{
	const bool bIsNight = DayNightCycle.IsValid() && DayNightCycle->IsNight();
	const TArray<FMobSpawnWeight> Allowed = BuildAllowedTypeWeights(Settings.TypeWeights, bIsNight);
	return SpawnRandom.PickWeightedType(Allowed);
}

TArray<FMobSpawnWeight> UMobSpawnerSystem::BuildAllowedTypeWeights(
	const TArray<FMobSpawnWeight>& Weights,
	const bool bIsNight)
{
	TArray<FMobSpawnWeight> Allowed;
	Allowed.Reserve(Weights.Num());
	for (const FMobSpawnWeight& Entry : Weights)
	{
		if (LamplighterMobRules::IsSpawnAllowed(Entry.MobType, bIsNight))
		{
			Allowed.Add(Entry);
		}
	}
	return Allowed;
}
