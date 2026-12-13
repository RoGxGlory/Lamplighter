#include "World/POIWorldSubsystem.h"

#include "AI/ConvergenceRules.h"
#include "BlockItemPickup.h"
#include "DayNightCycleSystem.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "MobCharacter.h"
#include "MobSpawnerSystem.h"
#include "PlayerVitalSystem.h"
#include "QuickSlotsInventorySystem.h"
#include "TimerManager.h"
#include "World/EntityRecordSubsystem.h"
#include "World/POILayout.h"
#include "WorldGenerator.h"

namespace
{
	constexpr float NestUpdateIntervalSeconds = 1.0f;

	float ResolveBlockScale(const AWorldGenerator* WorldGenerator)
	{
		return WorldGenerator ? FMath::Max(WorldGenerator->BlockScale, 1.0f) : 100.0f;
	}
}

bool LamplighterPOI::TakeContainerStack(
	FPOIContainerState& State,
	const int32 StackIndex,
	FPOIItemStack& OutTaken)
{
	if (!State.Remaining.IsValidIndex(StackIndex))
	{
		return false;
	}

	const FPOIItemStack& Stack = State.Remaining[StackIndex];
	if (Stack.BlockID == 0 || Stack.Count <= 0)
	{
		return false;
	}

	OutTaken = Stack;
	State.Remaining.RemoveAt(StackIndex);
	return true;
}

void UPOIWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UPOIWorldSubsystem::Deinitialize()
{
	StopNestTimer();
	Instances.Reset();
	ChunkIndex.Reset();
	CachedWorldGenerator.Reset();
	Super::Deinitialize();
}

void UPOIWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	CachedWorldGenerator = Cast<AWorldGenerator>(
		UGameplayStatics::GetActorOfClass(&InWorld, AWorldGenerator::StaticClass()));
	StartNestTimer();
}

void UPOIWorldSubsystem::StartNestTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			NestTimerHandle,
			this,
			&UPOIWorldSubsystem::OnNestTimer,
			NestUpdateIntervalSeconds,
			true);
	}
}

void UPOIWorldSubsystem::StopNestTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(NestTimerHandle);
	}
}

void UPOIWorldSubsystem::OnNestTimer()
{
	AWorldGenerator* WorldGenerator = ResolveWorldGenerator();
	UpdateNests(WorldGenerator);
	UpdateConvergence(WorldGenerator);
}

AWorldGenerator* UPOIWorldSubsystem::ResolveWorldGenerator()
{
	if (CachedWorldGenerator.IsValid())
	{
		return CachedWorldGenerator.Get();
	}
	if (UWorld* World = GetWorld())
	{
		CachedWorldGenerator = Cast<AWorldGenerator>(
			UGameplayStatics::GetActorOfClass(World, AWorldGenerator::StaticClass()));
	}
	return CachedWorldGenerator.Get();
}

void UPOIWorldSubsystem::RegisterLayout(const FPOILayout& Layout, AWorldGenerator* WorldGenerator)
{
	if (!Layout.IsValid())
	{
		return;
	}

	CachedWorldGenerator = WorldGenerator;

	const bool bNew = !Instances.Contains(Layout.RegionCoord);
	FPOIInstance& Instance = Instances.FindOrAdd(Layout.RegionCoord);
	if (bNew || Instance.Type == EPOIType::None)
	{
		Instance.RegionCoord = Layout.RegionCoord;
		Instance.Type = Layout.Type;
		Instance.NestId = LamplighterPOI::MakeNestId(Layout.RegionCoord);
		Instance.AngelNestRemaining = Layout.Type == EPOIType::Chapel ? LamplighterPOI::ChapelNestSize : 0;
		Instance.bNestSpawned = false;
		Instance.bNestCleared = false;
		Instance.bDiscovered = false;
		Instance.bVillageLit = false;
		Instance.LootedContainers.Reset();
	}

	Instance.Type = Layout.Type;
	Instance.PadOrigin = Layout.PadOrigin;
	Instance.AngelAnchors.Reset(Layout.AngelAnchors.Num());
	for (const FPOIAngelAnchor& Anchor : Layout.AngelAnchors)
	{
		Instance.AngelAnchors.Add(Anchor.Voxel);
	}

	IndexInstance(Instance, WorldGenerator);
}

bool UPOIWorldSubsystem::ResolveContainerAtVoxel(
	const FIntVector& Voxel,
	FPOIInstance*& OutInstance,
	FPOIContainerSpec& OutSpec,
	FVector& OutCenter,
	float& OutBlockScale,
	AWorldGenerator*& OutGenerator)
{
	OutInstance = nullptr;
	OutGenerator = nullptr;
	OutBlockScale = 1.0f;

	AWorldGenerator* WorldGenerator = ResolveWorldGenerator();
	if (!WorldGenerator)
	{
		return false;
	}

	const float BlockScale = ResolveBlockScale(WorldGenerator);
	const FVector Center(
		(static_cast<float>(Voxel.X) + 0.5f) * BlockScale,
		(static_cast<float>(Voxel.Y) + 0.5f) * BlockScale,
		(static_cast<float>(Voxel.Z) + 0.5f) * BlockScale);

	FPOIInstance* Instance = FindInstanceAtLocation(Center);
	if (!Instance || Instance->Type != EPOIType::Chapel)
	{
		return false;
	}

	const FPOILayout Layout = LamplighterPOI::BuildLayout(
		Instance->RegionCoord,
		WorldGenerator->WorldSeed,
		WorldGenerator->ChunkHeight,
		[WorldGenerator](const int32 X, const int32 Y)
		{
			return WorldGenerator->GetPredictedTerrainHeight(X, Y);
		},
		[WorldGenerator](const int32 X, const int32 Y)
		{
			return WorldGenerator->SampleBiomeAt(X, Y);
		},
		WorldGenerator->bForceChapelPOI);

	const FPOIContainerSpec* Spec = LamplighterPOI::FindContainerAtVoxel(Layout, Voxel);
	if (!Spec)
	{
		return false;
	}

	OutInstance = Instance;
	OutSpec = *Spec;
	OutCenter = Center;
	OutBlockScale = BlockScale;
	OutGenerator = WorldGenerator;
	return true;
}

FPOIContainerState* UPOIWorldSubsystem::FindOrCreateContainerState(
	FPOIInstance& Instance,
	const FPOIContainerSpec& Spec)
{
	if (FPOIContainerState* Existing = Instance.ContainerStates.FindByPredicate(
		[&Spec](const FPOIContainerState& State)
		{
			return State.Id == Spec.Id;
		}))
	{
		return Existing;
	}

	FPOIContainerState NewState;
	NewState.Id = Spec.Id;
	NewState.Remaining = Spec.DefaultContents;
	Instance.ContainerStates.Add(NewState);
	return &Instance.ContainerStates.Last();
}

void UPOIWorldSubsystem::DeliverContainerStack(
	AActor* Player,
	AWorldGenerator* WorldGenerator,
	const FPOIItemStack& Stack,
	const FVector& Center,
	const float BlockScale)
{
	if (!Player || !WorldGenerator || Stack.BlockID == 0 || Stack.Count <= 0)
	{
		return;
	}

	int32 Remaining = 0;
	UQuickSlotsInventorySystem::TryAddItemToPlayerInventory(
		Player, Stack.BlockID, Stack.Count, Remaining);

	if (Remaining > 0 && WorldGenerator->GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ABlockItemPickup* Pickup = WorldGenerator->GetWorld()->SpawnActor<ABlockItemPickup>(
			ABlockItemPickup::StaticClass(),
			Center + FVector(0.0f, 0.0f, BlockScale * 0.5f),
			FRotator::ZeroRotator,
			SpawnParams))
		{
			Pickup->InitializePickup(Stack.BlockID, Remaining, WorldGenerator->TerrainMaterial);
		}
	}
}

bool UPOIWorldSubsystem::GetContainerContentsAtVoxel(
	const FIntVector& Voxel,
	FName& OutContainerId,
	TArray<FPOIItemStack>& OutContents)
{
	OutContainerId = NAME_None;
	OutContents.Reset();

	FPOIInstance* Instance = nullptr;
	FPOIContainerSpec Spec;
	FVector Center;
	float BlockScale = 1.0f;
	AWorldGenerator* WorldGenerator = nullptr;
	if (!ResolveContainerAtVoxel(Voxel, Instance, Spec, Center, BlockScale, WorldGenerator))
	{
		return false;
	}

	if (Instance->LootedContainers.Contains(Spec.Id))
	{
		return false;
	}

	FPOIContainerState* State = FindOrCreateContainerState(*Instance, Spec);
	OutContainerId = Spec.Id;
	OutContents = State->Remaining;
	return true;
}

bool UPOIWorldSubsystem::TakeContainerStackAtVoxel(
	const FIntVector& Voxel,
	AActor* Player,
	const int32 StackIndex,
	FName& OutContainerId,
	FPOIItemStack& OutTaken,
	int32& OutRemainingStacks)
{
	OutContainerId = NAME_None;
	OutTaken = FPOIItemStack();
	OutRemainingStacks = 0;

	if (!Player)
	{
		return false;
	}

	FPOIInstance* Instance = nullptr;
	FPOIContainerSpec Spec;
	FVector Center;
	float BlockScale = 1.0f;
	AWorldGenerator* WorldGenerator = nullptr;
	if (!ResolveContainerAtVoxel(Voxel, Instance, Spec, Center, BlockScale, WorldGenerator))
	{
		return false;
	}
	if (Instance->LootedContainers.Contains(Spec.Id))
	{
		return false;
	}

	FPOIContainerState* State = FindOrCreateContainerState(*Instance, Spec);
	FPOIItemStack Stack;
	if (!LamplighterPOI::TakeContainerStack(*State, StackIndex, Stack))
	{
		return false;
	}

	DeliverContainerStack(Player, WorldGenerator, Stack, Center, BlockScale);

	OutContainerId = Spec.Id;
	OutTaken = Stack;
	OutRemainingStacks = State->Remaining.Num();
	if (State->Remaining.Num() == 0)
	{
		Instance->LootedContainers.AddUnique(Spec.Id);
	}

	UE_LOG(LogTemp, Log,
		TEXT("POI: took stack %d from container %s (%d remaining)."),
		StackIndex, *Spec.Id.ToString(), OutRemainingStacks);
	return true;
}

bool UPOIWorldSubsystem::TryLootContainerAtVoxel(
	const FIntVector& Voxel,
	AActor* Player,
	FName& OutContainerId,
	TArray<FPOIItemStack>& OutLoot)
{
	OutContainerId = NAME_None;
	OutLoot.Reset();

	if (!Player)
	{
		return false;
	}

	FPOIInstance* Instance = nullptr;
	FPOIContainerSpec Spec;
	FVector Center;
	float BlockScale = 1.0f;
	AWorldGenerator* WorldGenerator = nullptr;
	if (!ResolveContainerAtVoxel(Voxel, Instance, Spec, Center, BlockScale, WorldGenerator))
	{
		return false;
	}
	if (Instance->LootedContainers.Contains(Spec.Id))
	{
		return false;
	}

	FPOIContainerState* State = FindOrCreateContainerState(*Instance, Spec);
	OutContainerId = Spec.Id;
	OutLoot = State->Remaining;

	int32 TotalItems = 0;
	for (const FPOIItemStack& Stack : State->Remaining)
	{
		if (Stack.BlockID == 0 || Stack.Count <= 0)
		{
			continue;
		}
		DeliverContainerStack(Player, WorldGenerator, Stack, Center, BlockScale);
		TotalItems += Stack.Count;
	}

	// Evidence containers (journal pages, notes) have no block contents: grant XP instead.
	if (Spec.DefaultContents.Num() == 0)
	{
		if (UPlayerVitalSystem* Vitals = Player->FindComponentByClass<UPlayerVitalSystem>())
		{
			Vitals->AddXP(10);
		}
	}

	State->Remaining.Reset();
	Instance->LootedContainers.AddUnique(Spec.Id);
	UE_LOG(LogTemp, Log,
		TEXT("POI: looted container %s (%d item(s))."),
		*Spec.Id.ToString(),
		TotalItems);
	return true;
}

void UPOIWorldSubsystem::SetInstances(
	const TArray<FPOIInstance>& InInstances,
	AWorldGenerator* WorldGenerator)
{
	CachedWorldGenerator = WorldGenerator;
	Instances.Reset();
	for (const FPOIInstance& Source : InInstances)
	{
		if (!Source.IsValid())
		{
			continue;
		}
		FPOIInstance Instance = Source;
		if (Instance.NestId.IsNone())
		{
			Instance.NestId = LamplighterPOI::MakeNestId(Instance.RegionCoord);
		}
		Instances.Add(Instance.RegionCoord, Instance);
	}
	RebuildChunkIndex();
}

TArray<FPOIInstance> UPOIWorldSubsystem::GetInstancesArray() const
{
	TArray<FPOIInstance> Result;
	Result.Reserve(Instances.Num());
	for (const TPair<FIntPoint, FPOIInstance>& Pair : Instances)
	{
		Result.Add(Pair.Value);
	}
	return Result;
}

void UPOIWorldSubsystem::RebuildChunkIndex()
{
	ChunkIndex.Reset();
	for (const TPair<FIntPoint, FPOIInstance>& Pair : Instances)
	{
		IndexInstance(Pair.Value, ResolveWorldGenerator());
	}
}

void UPOIWorldSubsystem::IndexInstance(
	const FPOIInstance& Instance,
	AWorldGenerator* WorldGenerator)
{
	if (!Instance.IsValid())
	{
		return;
	}

	const float Scale = ResolveBlockScale(WorldGenerator);
	const float MinX = static_cast<float>(Instance.PadOrigin.X) * Scale;
	const float MinY = static_cast<float>(Instance.PadOrigin.Y) * Scale;
	const float MaxX = static_cast<float>(Instance.PadOrigin.X + LamplighterPOI::ChapelFootprint) * Scale;
	const float MaxY = static_cast<float>(Instance.PadOrigin.Y + LamplighterPOI::ChapelFootprint) * Scale;

	auto ToChunk = [WorldGenerator, Scale](const float X, const float Y)
	{
		if (WorldGenerator)
		{
			return WorldGenerator->WorldLocationToChunkCoord(FVector(X, Y, 0.0f));
		}
		return FChunkCoord(
			FMath::FloorToInt(X / (static_cast<float>(CHUNK_SIZE_X) * Scale)),
			FMath::FloorToInt(Y / (static_cast<float>(CHUNK_SIZE_Y) * Scale)));
	};

	const FChunkCoord Min = ToChunk(MinX, MinY);
	const FChunkCoord Max = ToChunk(MaxX - 1.0f, MaxY - 1.0f);
	for (int32 X = Min.X; X <= Max.X; ++X)
	{
		for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
		{
			ChunkIndex.FindOrAdd(FChunkCoord(X, Y)).Add(Instance.RegionCoord);
		}
	}
}

FPOIInstance* UPOIWorldSubsystem::FindInstanceAtLocation(const FVector& WorldLocation) const
{
	AWorldGenerator* WorldGenerator = CachedWorldGenerator.Get();
	const float Scale = ResolveBlockScale(WorldGenerator);

	FChunkCoord Chunk;
	if (WorldGenerator)
	{
		Chunk = WorldGenerator->WorldLocationToChunkCoord(WorldLocation);
	}
	else
	{
		Chunk = FChunkCoord(
			FMath::FloorToInt(WorldLocation.X / (static_cast<float>(CHUNK_SIZE_X) * Scale)),
			FMath::FloorToInt(WorldLocation.Y / (static_cast<float>(CHUNK_SIZE_Y) * Scale)));
	}

	const TSet<FIntPoint>* Regions = ChunkIndex.Find(Chunk);
	if (!Regions)
	{
		return nullptr;
	}

	for (const FIntPoint& Region : *Regions)
	{
		FPOIInstance* Instance = const_cast<FPOIInstance*>(Instances.Find(Region));
		if (!Instance)
		{
			continue;
		}

		const float Padding = static_cast<float>(LamplighterPOI::ChapelFeather) * Scale;
		const float MinX = static_cast<float>(Instance->PadOrigin.X) * Scale - Padding;
		const float MaxX = static_cast<float>(Instance->PadOrigin.X + LamplighterPOI::ChapelFootprint) * Scale + Padding;
		const float MinY = static_cast<float>(Instance->PadOrigin.Y) * Scale - Padding;
		const float MaxY = static_cast<float>(Instance->PadOrigin.Y + LamplighterPOI::ChapelFootprint) * Scale + Padding;
		const float MinZ = static_cast<float>(Instance->PadOrigin.Z - 8) * Scale;
		const float MaxZ = static_cast<float>(Instance->PadOrigin.Z + 24) * Scale;

		if (WorldLocation.X >= MinX && WorldLocation.X <= MaxX
			&& WorldLocation.Y >= MinY && WorldLocation.Y <= MaxY
			&& WorldLocation.Z >= MinZ && WorldLocation.Z <= MaxZ)
		{
			return Instance;
		}
	}
	return nullptr;
}

bool UPOIWorldSubsystem::GetPOIAtLocation(
	const FVector& WorldLocation,
	FPOIInstance& OutInstance) const
{
	if (const FPOIInstance* Found = FindInstanceAtLocation(WorldLocation))
	{
		OutInstance = *Found;
		return true;
	}
	return false;
}

int32 UPOIWorldSubsystem::GetInstanceCountInChunk(const FChunkCoord& Coord) const
{
	const TSet<FIntPoint>* Found = ChunkIndex.Find(Coord);
	return Found ? Found->Num() : 0;
}

void UPOIWorldSubsystem::GetInstancesInChunk(
	const FChunkCoord& Coord,
	TArray<FPOIInstance>& OutInstances) const
{
	OutInstances.Reset();
	const TSet<FIntPoint>* Regions = ChunkIndex.Find(Coord);
	if (!Regions)
	{
		return;
	}
	for (const FIntPoint& Region : *Regions)
	{
		if (const FPOIInstance* Instance = Instances.Find(Region))
		{
			OutInstances.Add(*Instance);
		}
	}
}

int32 UPOIWorldSubsystem::CountNestAngels(const FPOIInstance& Instance) const
{
	if (UWorld* World = GetWorld())
	{
		if (const UEntityRecordSubsystem* Records = World->GetSubsystem<UEntityRecordSubsystem>())
		{
			int32 Alive = 0;
			for (const TPair<uint64, FEntityRecord>& Pair : Records->GetRecords())
			{
				if (Pair.Value.bAlive && Pair.Value.NestId == Instance.NestId)
				{
					++Alive;
				}
			}
			return Alive;
		}
	}
	return 0;
}

void UPOIWorldSubsystem::SpawnNestAngels(
	FPOIInstance& Instance,
	AWorldGenerator* WorldGenerator)
{
	if (!WorldGenerator || Instance.AngelAnchors.IsEmpty())
	{
		return;
	}

	UMobSpawnerSystem* Spawner = WorldGenerator->FindComponentByClass<UMobSpawnerSystem>();
	TSubclassOf<AMobCharacter> AngelClass;
	if (Spawner)
	{
		AngelClass = Spawner->MobClasses.FindRef(EMobType::WeepingAngel);
	}
	if (!AngelClass)
	{
		AngelClass = LoadClass<AMobCharacter>(
			nullptr,
			TEXT("/Game/Blueprints/Mobs/BP_WeepingAngel.BP_WeepingAngel_C"));
	}
	if (!AngelClass)
	{
		return;
	}

	const float Scale = ResolveBlockScale(WorldGenerator);
	UEntityRecordSubsystem* Records = GetWorld()
		? GetWorld()->GetSubsystem<UEntityRecordSubsystem>()
		: nullptr;

	int32 Spawned = 0;
	const int32 Count = FMath::Min(Instance.AngelAnchors.Num(), LamplighterPOI::ChapelNestSize);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FIntVector& Anchor = Instance.AngelAnchors[Index];
		const FVector Location(
			(static_cast<float>(Anchor.X) + 0.5f) * Scale,
			(static_cast<float>(Anchor.Y) + 0.5f) * Scale,
			static_cast<float>(Anchor.Z) * Scale + 95.0f);

		AMobCharacter* Mob = Spawner
			? Spawner->SpawnMob(AngelClass, Location)
			: nullptr;
		if (!Mob)
		{
			continue;
		}

		Mob->NestId = Instance.NestId;
		Mob->POIRegion = Instance.RegionCoord;
		Mob->bPersistent = true;
		if (Records)
		{
			Records->UpdateRecordFromActor(Mob);
		}
		++Spawned;
	}

	if (Spawned > 0)
	{
		Instance.bNestSpawned = true;
		Instance.AngelNestRemaining = Spawned;
		Instance.bNestCleared = false;
	}
}

void UPOIWorldSubsystem::UpdateNests(AWorldGenerator* WorldGenerator)
{
	if (!WorldGenerator)
	{
		return;
	}
	CachedWorldGenerator = WorldGenerator;

	const float Scale = ResolveBlockScale(WorldGenerator);
	for (TPair<FIntPoint, FPOIInstance>& Pair : Instances)
	{
		FPOIInstance& Instance = Pair.Value;
		if (Instance.Type != EPOIType::Chapel)
		{
			continue;
		}

		if (Instance.bNestCleared)
		{
			Instance.AngelNestRemaining = 0;
			continue;
		}

		if (Instance.bNestSpawned)
		{
			const int32 Alive = CountNestAngels(Instance);
			if (Alive < Instance.AngelNestRemaining)
			{
				Instance.AngelNestRemaining = Alive;
			}
			if (Instance.AngelNestRemaining <= 0)
			{
				Instance.AngelNestRemaining = 0;
				Instance.bNestCleared = true;
			}
			continue;
		}

		if (Instance.AngelAnchors.IsEmpty())
		{
			continue;
		}

		bool bAllAnchorsTicking = true;
		for (const FIntVector& Anchor : Instance.AngelAnchors)
		{
			const FVector Location(static_cast<float>(Anchor.X) * Scale,
				static_cast<float>(Anchor.Y) * Scale,
				static_cast<float>(Anchor.Z) * Scale);
			if (!WorldGenerator->IsWorldLocationEntityTicking(Location))
			{
				bAllAnchorsTicking = false;
				break;
			}
		}
		if (!bAllAnchorsTicking)
		{
			continue;
		}

		SpawnNestAngels(Instance, WorldGenerator);
	}
}

void UPOIWorldSubsystem::UpdateConvergence(AWorldGenerator* WorldGenerator)
{
	if (!WorldGenerator)
	{
		return;
	}
	UDayNightCycleSystem* DayNight = WorldGenerator->FindComponentByClass<UDayNightCycleSystem>();
	if (!DayNight)
	{
		return;
	}

	const bool bNight = !DayNight->IsDay();
	if (!bNight)
	{
		bWasNight = false;
		return;
	}

	// Spawn on the day -> night transition, once per night.
	if (bWasNight)
	{
		return;
	}
	bWasNight = true;

	const int32 NightIndex = DayNight->GetDayCount();
	if (NightIndex == LastConvergenceNight)
	{
		return;
	}
	LastConvergenceNight = NightIndex;

	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player)
	{
		return;
	}

	UMobSpawnerSystem* Spawner = WorldGenerator->FindComponentByClass<UMobSpawnerSystem>();
	if (!Spawner)
	{
		return;
	}

	TSubclassOf<AMobCharacter> AngelClass = Spawner->MobClasses.FindRef(EMobType::WeepingAngel);
	if (!AngelClass)
	{
		AngelClass = LoadClass<AMobCharacter>(
			nullptr,
			TEXT("/Game/Blueprints/Mobs/BP_WeepingAngel.BP_WeepingAngel_C"));
	}
	if (!AngelClass)
	{
		return;
	}

	// Count existing convergence Angels first: they are tagged so a reload does not duplicate
	// the whole night wave.
	ConvergenceAngels.RemoveAll([](const TWeakObjectPtr<AMobCharacter>& Mob)
	{
		return !Mob.IsValid() || !Mob->bIsAlive;
	});
	TSet<AMobCharacter*> Known;
	for (const TWeakObjectPtr<AMobCharacter>& Mob : ConvergenceAngels)
	{
		if (Mob.IsValid())
		{
			Known.Add(Mob.Get());
		}
	}
	for (TActorIterator<AMobCharacter> It(GetWorld()); It; ++It)
	{
		if (It->bIsAlive
			&& It->NestId == LamplighterConvergence::GetConvergenceNestId()
			&& !Known.Contains(*It))
		{
			ConvergenceAngels.Add(*It);
			Known.Add(*It);
		}
	}

	const int32 Strength = LamplighterConvergence::ComputeConvergenceStrength(NightIndex);
	int32 ToSpawn = FMath::Max(0, Strength - ConvergenceAngels.Num());
	if (ToSpawn <= 0)
	{
		return;
	}

	const float Scale = ResolveBlockScale(WorldGenerator);
	const FVector PlayerLocation = Player->GetActorLocation();
	FRandomStream Stream(WorldGenerator->WorldSeed ^ (NightIndex * 7919));
	UEntityRecordSubsystem* Records = GetWorld()
		? GetWorld()->GetSubsystem<UEntityRecordSubsystem>()
		: nullptr;

	for (int32 Spawned = 0; Spawned < ToSpawn; ++Spawned)
	{
		bool bFound = false;
		FIntVector FloorVoxel = FIntVector::ZeroValue;

		for (int32 Attempt = 0; Attempt < 32 && !bFound; ++Attempt)
		{
			const float Angle = Stream.FRandRange(0.0f, 2.0f * PI);
			const float Distance = Stream.FRandRange(
				LamplighterConvergence::MinSpawnRadiusBlocks * Scale,
				LamplighterConvergence::SpawnRadiusBlocks * Scale);
			const float WorldX = PlayerLocation.X + FMath::Cos(Angle) * Distance;
			const float WorldY = PlayerLocation.Y + FMath::Sin(Angle) * Distance;

			if (!WorldGenerator->IsWorldLocationEntityTicking(FVector(WorldX, WorldY, PlayerLocation.Z)))
			{
				continue;
			}

			const int32 VoxelX = FMath::FloorToInt(WorldX / Scale);
			const int32 VoxelY = FMath::FloorToInt(WorldY / Scale);
			for (int32 VoxelZ = WorldGenerator->ChunkHeight - 2; VoxelZ >= 2; --VoxelZ)
			{
				if (!Spawner->IsValidSpawnSurface(VoxelX, VoxelY, VoxelZ))
				{
					continue;
				}
				if (Spawner->CalculateLightLevel(FIntVector(VoxelX, VoxelY, VoxelZ + 1)) > 6)
				{
					break;
				}
				FloorVoxel = FIntVector(VoxelX, VoxelY, VoxelZ);
				bFound = true;
				break;
			}
		}

		if (!bFound)
		{
			continue;
		}

		const FVector SpawnLocation(
			(static_cast<float>(FloorVoxel.X) + 0.5f) * Scale,
			(static_cast<float>(FloorVoxel.Y) + 0.5f) * Scale,
			static_cast<float>(FloorVoxel.Z + 1) * Scale + 95.0f);

		AMobCharacter* Mob = Spawner->SpawnMob(AngelClass, SpawnLocation);
		if (!Mob)
		{
			continue;
		}

		Mob->NestId = LamplighterConvergence::GetConvergenceNestId();
		Mob->POIRegion = FIntPoint::ZeroValue;
		Mob->bPersistent = false;
		ConvergenceAngels.Add(Mob);
		if (Records)
		{
			Records->UpdateRecordFromActor(Mob);
		}
	}

	UE_LOG(LogTemp, Log,
		TEXT("POI: night %d convergence strength %d, %d Angel(s) near the player."),
		NightIndex,
		Strength,
		ConvergenceAngels.Num());
}
