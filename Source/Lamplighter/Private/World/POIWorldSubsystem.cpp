#include "World/POIWorldSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "MobCharacter.h"
#include "MobSpawnerSystem.h"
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
	UpdateNests(ResolveWorldGenerator());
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
