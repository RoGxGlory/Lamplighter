#include "World/EntityRecordSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MobCharacter.h"
#include "MobSpawnerSystem.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"
#include "TimerManager.h"
#include "WorldGenerator.h"

namespace
{
	constexpr uint32 EntityRecordMagic = 0x454E5459; // 'ENTY'
	constexpr int32 EntityRecordVersion = 2;
	constexpr int32 MinEntityRecordVersion = 1;
	constexpr int32 MaxEntityRecords = 1000000;
	constexpr int32 MaxActivationsPerPass = 8;
	constexpr float ActivationIntervalSeconds = 0.5f;
}

void UEntityRecordSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UEntityRecordSubsystem::Deinitialize()
{
	StopActivationTimer();
	ClearAll();
	Super::Deinitialize();
}

void UEntityRecordSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	StartActivationTimer();
}

FEntityRecord UEntityRecordSubsystem::RegisterActor(AMobCharacter* Mob)
{
	if (!Mob)
	{
		return FEntityRecord();
	}

	if (Mob->EntityId == 0)
	{
		Mob->EntityId = NextEntityId++;
		Mob->bEntityIdAssigned = true;
	}

	if (FEntityRecord* Existing = Records.Find(Mob->EntityId))
	{
		UnindexRecord(*Existing);
	}

	FEntityRecord& Record = Records.FindOrAdd(Mob->EntityId);
	Record.EntityId = Mob->EntityId;
	Record.MobType = Mob->MobType;
	Record.Location = Mob->GetActorLocation();
	Record.Yaw = Mob->GetActorRotation().Yaw;
	Record.Health = Mob->CurrentHealth;
	Record.bAlive = Mob->bIsAlive;
	Record.bPersistent = Mob->bPersistent;
	Record.NestId = Mob->NestId;
	Record.POIRegion = Mob->POIRegion;
	ActiveActors.Add(Mob->EntityId, Mob);
	IndexRecord(Record);
	return Record;
}

void UEntityRecordSubsystem::RegisterActiveActor(AMobCharacter* Mob)
{
	if (!Mob)
	{
		return;
	}

	if (Mob->EntityId == 0)
	{
		RegisterActor(Mob);
		return;
	}

	if (FEntityRecord* Existing = Records.Find(Mob->EntityId))
	{
		UnindexRecord(*Existing);
	}

	FEntityRecord& Record = Records.FindOrAdd(Mob->EntityId);
	Record.EntityId = Mob->EntityId;
	Record.MobType = Mob->MobType;
	Record.Location = Mob->GetActorLocation();
	Record.Yaw = Mob->GetActorRotation().Yaw;
	Record.Health = Mob->CurrentHealth;
	Record.bAlive = Mob->bIsAlive;
	Record.bPersistent = Mob->bPersistent;
	Record.NestId = Mob->NestId;
	Record.POIRegion = Mob->POIRegion;
	ActiveActors.Add(Mob->EntityId, Mob);
	IndexRecord(Record);
}

void UEntityRecordSubsystem::UnregisterActiveActor(AMobCharacter* Mob)
{
	if (Mob && Mob->EntityId != 0)
	{
		ActiveActors.Remove(Mob->EntityId);
	}
}

void UEntityRecordSubsystem::RemoveRecord(const uint64 EntityId)
{
	if (EntityId == 0)
	{
		return;
	}
	if (const FEntityRecord* Existing = Records.Find(EntityId))
	{
		UnindexRecord(*Existing);
	}
	ActiveActors.Remove(EntityId);
	Records.Remove(EntityId);
}

void UEntityRecordSubsystem::UpdateRecordFromActor(AMobCharacter* Mob)
{
	if (!Mob || Mob->EntityId == 0)
	{
		return;
	}

	FEntityRecord* Record = Records.Find(Mob->EntityId);
	if (!Record)
	{
		return;
	}

	if (Mob->WorldGenerator.IsValid())
	{
		IndexWorldGenerator = Mob->WorldGenerator;
	}

	const FChunkCoord OldChunk = ComputeChunkForLocation(Record->Location);
	Record->MobType = Mob->MobType;
	Record->Location = Mob->GetActorLocation();
	Record->Yaw = Mob->GetActorRotation().Yaw;
	Record->Health = Mob->CurrentHealth;
	Record->bAlive = Mob->bIsAlive;
	Record->bPersistent = Mob->bPersistent;
	Record->NestId = Mob->NestId;
	Record->POIRegion = Mob->POIRegion;
	const FChunkCoord NewChunk = ComputeChunkForLocation(Record->Location);
	MoveRecordInIndex(Mob->EntityId, OldChunk, NewChunk);
}

void UEntityRecordSubsystem::DeactivateActor(AMobCharacter* Mob)
{
	if (!Mob)
	{
		return;
	}

	UpdateRecordFromActor(Mob);
	ActiveActors.Remove(Mob->EntityId);
	Mob->Destroy();
}

AMobCharacter* UEntityRecordSubsystem::ActivateRecord(
	const FEntityRecord& Record,
	AWorldGenerator* WorldGenerator)
{
	const FEntityRecord SavedRecord = Record;
	if (!WorldGenerator || !SavedRecord.bAlive || SavedRecord.EntityId == 0)
	{
		return nullptr;
	}

	auto* Spawner = WorldGenerator->FindComponentByClass<UMobSpawnerSystem>();
	TSubclassOf<AMobCharacter> MobClass = nullptr;
	if (Spawner)
	{
		if (const TSubclassOf<AMobCharacter>* Found = Spawner->MobClasses.Find(SavedRecord.MobType))
		{
			MobClass = *Found;
		}
	}
	if (!MobClass)
	{
		MobClass = AMobCharacter::StaticClass();
	}

	UWorld* World = WorldGenerator->GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const FTransform SpawnTransform(FRotator(0.0f, SavedRecord.Yaw, 0.0f), SavedRecord.Location);
	AMobCharacter* Mob = World->SpawnActorDeferred<AMobCharacter>(
		MobClass,
		SpawnTransform,
		nullptr,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Mob)
	{
		return nullptr;
	}

	// Preserve the record across BeginPlay: registration runs during FinishSpawning and would
	// otherwise overwrite the saved type/health with the Blueprint defaults.
	Mob->EntityId = SavedRecord.EntityId;
	Mob->bEntityIdAssigned = true;
	Mob->MobType = SavedRecord.MobType;
	Mob->CurrentHealth = SavedRecord.Health;
	UGameplayStatics::FinishSpawningActor(Mob, SpawnTransform);

	Mob->InitializeMob(SavedRecord.MobType, WorldGenerator);
	Mob->bPersistent = SavedRecord.bPersistent;
	Mob->NestId = SavedRecord.NestId;
	Mob->POIRegion = SavedRecord.POIRegion;
	Mob->SetHealthValue(SavedRecord.Health);
	Mob->bIsAlive = SavedRecord.bAlive && Mob->CurrentHealth > 0.0f;
	Mob->SetActorLocationAndRotation(SavedRecord.Location, FRotator(0.0f, SavedRecord.Yaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);

	// The saved transform may now be inside geometry (an edited block, a regenerated cave).
	// Snap the capsule onto the floor below it; keep the saved location when no floor exists.
	if (Spawner)
	{
		Spawner->PlaceMobOnFloor(Mob, SavedRecord.Location);
	}

	UpdateRecordFromActor(Mob);
	return Mob;
}

void UEntityRecordSubsystem::UpdateActivation(AWorldGenerator* WorldGenerator)
{
	if (!WorldGenerator)
	{
		return;
	}

	// Persistent mobs must not spawn while the voxel ring is still publishing collision:
	// they would fall through the missing floor or be embedded when the mesh arrives.
	if (!WorldGenerator->IsPlayerReleased())
	{
		return;
	}

	if (!bSpatialIndexBuilt || IndexWorldGenerator.Get() != WorldGenerator)
	{
		RebuildSpatialIndex(WorldGenerator);
	}

	// First capture/destroy actors that left entity-ticking chunks.
	TArray<AMobCharacter*> ActorsToDeactivate;
	for (const TPair<uint64, TWeakObjectPtr<AMobCharacter>>& Pair : ActiveActors)
	{
		AMobCharacter* Mob = Pair.Value.Get();
		if (!Mob)
		{
			continue;
		}
		if (!WorldGenerator->IsWorldLocationEntityTicking(Mob->GetActorLocation()))
		{
			ActorsToDeactivate.Add(Mob);
		}
	}
	for (AMobCharacter* Mob : ActorsToDeactivate)
	{
		DeactivateActor(Mob);
	}

	// Then reactivate records whose chunks are simulated again. Only chunks that actually hold
	// records are visited; candidates are sorted by entity id so the activation order is
	// deterministic regardless of TMap iteration order.
	TArray<uint64> Candidates;
	for (const TPair<FChunkCoord, TSet<uint64>>& Pair : RecordsByChunk)
	{
		// A record must not spawn into a generated-but-uncollided chunk: the floor trace fails
		// and the mob stands inside the terrain once the collision mesh arrives.
		if (!WorldGenerator->IsChunkEntityTicking(Pair.Key)
			|| !WorldGenerator->IsChunkCollisionReady(Pair.Key))
		{
			continue;
		}
		for (const uint64 EntityId : Pair.Value)
		{
			const FEntityRecord* Record = Records.Find(EntityId);
			if (Record && Record->bAlive && !ActiveActors.Contains(EntityId))
			{
				Candidates.Add(EntityId);
			}
		}
	}

	Candidates.Sort();
	const int32 ActivationCount = FMath::Min(Candidates.Num(), MaxActivationsPerPass);
	for (int32 Index = 0; Index < ActivationCount; ++Index)
	{
		if (const FEntityRecord* Record = Records.Find(Candidates[Index]))
		{
			ActivateRecord(*Record, WorldGenerator);
		}
	}
}

bool UEntityRecordSubsystem::SaveRecords(const AWorldGenerator* WorldGenerator)
{
	if (!WorldGenerator)
	{
		return false;
	}

	RefreshAllActiveRecords();

	const FString FilePath = GetRecordsFilePath(WorldGenerator);
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	PlatformFile.CreateDirectoryTree(*FPaths::GetPath(FilePath));

	FBufferArchive Archive;
	uint32 Magic = EntityRecordMagic;
	int32 Version = EntityRecordVersion;
	Archive << Magic;
	Archive << Version;
	Archive << NextEntityId;

	int32 Count = Records.Num();
	Archive << Count;
	for (const TPair<uint64, FEntityRecord>& Pair : Records)
	{
		const FEntityRecord& Record = Pair.Value;
		uint64 EntityId = Record.EntityId;
		uint8 MobType = static_cast<uint8>(Record.MobType);
		FVector Location = Record.Location;
		float Yaw = Record.Yaw;
		float Health = Record.Health;
		bool bAlive = Record.bAlive;
		bool bPersistent = Record.bPersistent;
		FName NestId = Record.NestId;
		FIntPoint POIRegion = Record.POIRegion;
		Archive << EntityId;
		Archive << MobType;
		Archive << Location;
		Archive << Yaw;
		Archive << Health;
		Archive << bAlive;
		Archive << bPersistent;
		Archive << NestId;
		Archive << POIRegion;
	}

	return FFileHelper::SaveArrayToFile(Archive, *FilePath);
}

bool UEntityRecordSubsystem::LoadRecords(AWorldGenerator* WorldGenerator)
{
	if (!WorldGenerator)
	{
		return false;
	}

	const FString FilePath = GetRecordsFilePath(WorldGenerator);
	TArray<uint8> FileBytes;
	if (!FFileHelper::LoadFileToArray(FileBytes, *FilePath) || FileBytes.Num() < 20)
	{
		return false;
	}

	FMemoryReader Reader(FileBytes);
	uint32 Magic = 0;
	int32 Version = 0;
	uint64 LoadedNextId = 1;
	Reader << Magic;
	Reader << Version;
	if (Magic != EntityRecordMagic || Version < MinEntityRecordVersion || Version > EntityRecordVersion)
	{
		return false;
	}
	Reader << LoadedNextId;

	int32 Count = 0;
	Reader << Count;
	if (Count < 0 || Count > MaxEntityRecords)
	{
		return false;
	}

	// Merge with records already created by placed actors during BeginPlay. The live Actor wins
	// for an id it already owns; the file supplies every inactive record.
	NextEntityId = FMath::Max<uint64>(NextEntityId, LoadedNextId);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FEntityRecord Record;
		uint8 MobType = 0;
		Reader << Record.EntityId;
		Reader << MobType;
		Reader << Record.Location;
		Reader << Record.Yaw;
		Reader << Record.Health;
		Reader << Record.bAlive;
		Reader << Record.bPersistent;
		if (Version >= 2)
		{
			Reader << Record.NestId;
			Reader << Record.POIRegion;
		}
		Record.MobType = static_cast<EMobType>(MobType);
		if (!Reader.IsError() && Record.EntityId != 0)
		{
			Records.FindOrAdd(Record.EntityId, Record);
			NextEntityId = FMath::Max<uint64>(NextEntityId, Record.EntityId + 1);
		}
	}

	RebuildSpatialIndex(WorldGenerator);
	return !Reader.IsError();
}

void UEntityRecordSubsystem::ClearAll()
{
	Records.Reset();
	ActiveActors.Reset();
	RecordsByChunk.Reset();
	IndexWorldGenerator.Reset();
	bSpatialIndexBuilt = false;
	NextEntityId = 1;
}

int32 UEntityRecordSubsystem::GetActiveActorCount() const
{
	int32 Count = 0;
	for (const TPair<uint64, TWeakObjectPtr<AMobCharacter>>& Pair : ActiveActors)
	{
		Count += Pair.Value.IsValid() ? 1 : 0;
	}
	return Count;
}

bool UEntityRecordSubsystem::GetRecord(const uint64 EntityId, FEntityRecord& OutRecord) const
{
	if (const FEntityRecord* Found = Records.Find(EntityId))
	{
		OutRecord = *Found;
		return true;
	}
	return false;
}

int32 UEntityRecordSubsystem::GetRecordCountInChunk(const FChunkCoord& Coord) const
{
	const TSet<uint64>* Found = RecordsByChunk.Find(Coord);
	return Found ? Found->Num() : 0;
}

void UEntityRecordSubsystem::GetRecordsInChunk(const FChunkCoord& Coord, TArray<FEntityRecord>& OutRecords) const
{
	OutRecords.Reset();
	const TSet<uint64>* Found = RecordsByChunk.Find(Coord);
	if (!Found)
	{
		return;
	}

	TArray<uint64> Ids = Found->Array();
	Ids.Sort();
	OutRecords.Reserve(Ids.Num());
	for (const uint64 EntityId : Ids)
	{
		if (const FEntityRecord* Record = Records.Find(EntityId))
		{
			OutRecords.Add(*Record);
		}
	}
}

bool UEntityRecordSubsystem::GetRecordChunk(const uint64 EntityId, FChunkCoord& OutChunk) const
{
	const FEntityRecord* Record = Records.Find(EntityId);
	if (!Record)
	{
		return false;
	}
	OutChunk = ComputeChunkForLocation(Record->Location);
	return true;
}

FChunkCoord UEntityRecordSubsystem::ComputeChunkForLocation(const FVector& Location) const
{
	if (IndexWorldGenerator.IsValid())
	{
		return IndexWorldGenerator->WorldLocationToChunkCoord(Location);
	}

	// Fallback for records registered before a WorldGenerator is known (and for unit tests):
	// the shipped default block scale is 100 cm.
	constexpr float DefaultBlockScale = 100.0f;
	return FChunkCoord(
		FMath::FloorToInt(Location.X / (static_cast<float>(CHUNK_SIZE_X) * DefaultBlockScale)),
		FMath::FloorToInt(Location.Y / (static_cast<float>(CHUNK_SIZE_Y) * DefaultBlockScale)));
}

void UEntityRecordSubsystem::IndexRecord(const FEntityRecord& Record)
{
	if (Record.EntityId == 0)
	{
		return;
	}
	RecordsByChunk.FindOrAdd(ComputeChunkForLocation(Record.Location)).Add(Record.EntityId);
}

void UEntityRecordSubsystem::UnindexRecord(const FEntityRecord& Record)
{
	if (Record.EntityId == 0)
	{
		return;
	}
	const FChunkCoord Chunk = ComputeChunkForLocation(Record.Location);
	if (TSet<uint64>* Ids = RecordsByChunk.Find(Chunk))
	{
		Ids->Remove(Record.EntityId);
		if (Ids->Num() == 0)
		{
			RecordsByChunk.Remove(Chunk);
		}
	}
}

void UEntityRecordSubsystem::MoveRecordInIndex(
	const uint64 EntityId,
	const FChunkCoord& OldChunk,
	const FChunkCoord& NewChunk)
{
	if (EntityId == 0 || OldChunk == NewChunk)
	{
		return;
	}

	if (TSet<uint64>* OldIds = RecordsByChunk.Find(OldChunk))
	{
		OldIds->Remove(EntityId);
		if (OldIds->Num() == 0)
		{
			RecordsByChunk.Remove(OldChunk);
		}
	}
	RecordsByChunk.FindOrAdd(NewChunk).Add(EntityId);
}

void UEntityRecordSubsystem::RebuildSpatialIndex(AWorldGenerator* WorldGenerator)
{
	IndexWorldGenerator = WorldGenerator;
	RecordsByChunk.Reset();
	RecordsByChunk.Reserve(Records.Num());
	for (const TPair<uint64, FEntityRecord>& Pair : Records)
	{
		IndexRecord(Pair.Value);
	}
	bSpatialIndexBuilt = WorldGenerator != nullptr;
}

AMobCharacter* UEntityRecordSubsystem::FindMobForRecord(const uint64 EntityId) const
{
	const TWeakObjectPtr<AMobCharacter>* Found = ActiveActors.Find(EntityId);
	return Found ? Found->Get() : nullptr;
}

FString UEntityRecordSubsystem::GetRecordsFilePath(const AWorldGenerator* WorldGenerator) const
{
	if (!WorldGenerator)
	{
		return FString();
	}
	return FPaths::Combine(
		FPaths::ProjectSavedDir(),
		TEXT("SaveGames"),
		FString::Printf(TEXT("World_%d"), WorldGenerator->WorldSeed),
		TEXT("Entities.dat"));
}

void UEntityRecordSubsystem::RefreshAllActiveRecords()
{
	for (const TPair<uint64, TWeakObjectPtr<AMobCharacter>>& Pair : ActiveActors)
	{
		if (AMobCharacter* Mob = Pair.Value.Get())
		{
			UpdateRecordFromActor(Mob);
		}
	}
}

void UEntityRecordSubsystem::StartActivationTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			ActivationTimerHandle,
			this,
			&UEntityRecordSubsystem::OnActivationTimer,
			ActivationIntervalSeconds,
			true);
	}
}

void UEntityRecordSubsystem::StopActivationTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ActivationTimerHandle);
	}
}

void UEntityRecordSubsystem::OnActivationTimer()
{
	if (UWorld* World = GetWorld())
	{
		if (AWorldGenerator* WorldGenerator = Cast<AWorldGenerator>(
			UGameplayStatics::GetActorOfClass(World, AWorldGenerator::StaticClass())))
		{
			UpdateActivation(WorldGenerator);
		}
	}
}
