#pragma once

#include "CoreMinimal.h"
#include "MobTypes.h"
#include "VoxelDataTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "EntityRecordSubsystem.generated.h"

class AMobCharacter;
class AWorldGenerator;
class UMobSpawnerSystem;

/** Stable plain-data representation of one mob while it has no active Actor. */
struct LAMPLIGHTER_API FEntityRecord
{
	uint64 EntityId = 0;
	EMobType MobType = EMobType::RockElemental;
	FVector Location = FVector::ZeroVector;
	float Yaw = 0.0f;
	float Health = 20.0f;
	bool bAlive = true;
	bool bPersistent = true;

	/** POI nest membership; empty for natural spawns. */
	FName NestId;
	FIntPoint POIRegion = FIntPoint::ZeroValue;

	bool operator==(const FEntityRecord& Other) const = default;
};

/**
 * Owns stable mob records and activation.
 *
 * Active actors are the simulation representation. Every mob also has a record; when the actor
 * leaves an EntityTicking chunk it is captured into that record and destroyed, then restored when
 * its chunk becomes simulated again. This is the Minecraft persistent-entity-section pattern
 * expressed as a World subsystem.
 */
UCLASS()
class LAMPLIGHTER_API UEntityRecordSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Register an actor that came from the spawner or was placed manually. */
	FEntityRecord RegisterActor(AMobCharacter* Mob);

	/** Register an actor whose stable id was assigned before FinishSpawning. */
	void RegisterActiveActor(AMobCharacter* Mob);

	/** Remove the active mapping but keep the persistent record. */
	void UnregisterActiveActor(AMobCharacter* Mob);

	/** Remove the record permanently (death, explicit cleanup). */
	void RemoveRecord(uint64 EntityId);

	/** Capture position, type, and health from an active actor. */
	void UpdateRecordFromActor(AMobCharacter* Mob);

	/** Capture the actor into its record and destroy the Actor. */
	void DeactivateActor(AMobCharacter* Mob);

	/** Spawn the Actor for a record when its chunk is entity-ticking. */
	AMobCharacter* ActivateRecord(const FEntityRecord& Record, AWorldGenerator* WorldGenerator);

	/** Run one activation/deactivation pass. */
	void UpdateActivation(AWorldGenerator* WorldGenerator);

	/** Save all records after refreshing active actors. Returns false on I/O failure. */
	bool SaveRecords(const AWorldGenerator* WorldGenerator);

	/** Load records for a world. Returns false when no save exists or the file is invalid. */
	bool LoadRecords(AWorldGenerator* WorldGenerator);

	void ClearAll();

	UFUNCTION(BlueprintPure, Category = "Entity|Records")
	int32 GetRecordCount() const { return Records.Num(); }

	UFUNCTION(BlueprintPure, Category = "Entity|Records")
	int32 GetActiveActorCount() const;

	bool GetRecord(uint64 EntityId, FEntityRecord& OutRecord) const;
	const TMap<uint64, FEntityRecord>& GetRecords() const { return Records; }

	/**
	 * Number of records whose last known position falls in the given chunk.
	 * The index is maintained on every record write; it is not recomputed per query.
	 */
	UFUNCTION(BlueprintPure, Category = "Entity|Records")
	int32 GetRecordCountInChunk(const FChunkCoord& Coord) const;

	/** Copy every record indexed in a chunk. Order is by ascending entity id. */
	void GetRecordsInChunk(const FChunkCoord& Coord, TArray<FEntityRecord>& OutRecords) const;

	/** Chunk of a record's last known position; false when the id is unknown. */
	bool GetRecordChunk(uint64 EntityId, FChunkCoord& OutChunk) const;

	/** Next stable id, persisted with the record file. */
	uint64 GetNextEntityId() const { return NextEntityId; }

	/** Stop record activation (benchmarks and tests that must not spawn persistent mobs). */
	void StopActivationTimer();

private:
	void StartActivationTimer();
	void OnActivationTimer();
	AMobCharacter* FindMobForRecord(uint64 EntityId) const;
	FString GetRecordsFilePath(const AWorldGenerator* WorldGenerator) const;
	void RefreshAllActiveRecords();

	/** Chunk key used by the index. Prefers the live world generator's own chunk mapping. */
	FChunkCoord ComputeChunkForLocation(const FVector& Location) const;

	/** Add, move, or remove one record in the chunk index. */
	void IndexRecord(const FEntityRecord& Record);
	void UnindexRecord(const FEntityRecord& Record);
	void MoveRecordInIndex(uint64 EntityId, const FChunkCoord& OldChunk, const FChunkCoord& NewChunk);

	/** Rebuild the index after the world generator becomes available (or a load). */
	void RebuildSpatialIndex(AWorldGenerator* WorldGenerator);

	TMap<uint64, FEntityRecord> Records;
	TMap<uint64, TWeakObjectPtr<AMobCharacter>> ActiveActors;

	/** Chunk -> record ids. Keeps activation proportional to chunks with records, not total records. */
	TMap<FChunkCoord, TSet<uint64>> RecordsByChunk;
	TWeakObjectPtr<AWorldGenerator> IndexWorldGenerator;
	bool bSpatialIndexBuilt = false;

	uint64 NextEntityId = 1;
	FTimerHandle ActivationTimerHandle;
};
