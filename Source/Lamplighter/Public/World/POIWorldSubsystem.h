// LAMPLIGHTER - POI instance index, deterministic registration, and Angel nests.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VoxelDataTypes.h"
#include "World/POITypes.h"
#include "POIWorldSubsystem.generated.h"

class AWorldGenerator;

/**
 * Owns the runtime POI records and their chunk index.
 *
 * Geometry comes from `LamplighterPOI::BuildLayout`; this subsystem stores the small per-POI
 * state (nest remaining, looted containers, discovery) and drives the chapel Angel nest.
 */
UCLASS()
class LAMPLIGHTER_API UPOIWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Create or refresh the record for a layout. Preserves runtime nest/loot state. */
	void RegisterLayout(const FPOILayout& Layout, AWorldGenerator* WorldGenerator);

	/** Replace all records (save load). Rebuilds the chunk index. */
	void SetInstances(const TArray<FPOIInstance>& InInstances, AWorldGenerator* WorldGenerator);

	const TMap<FIntPoint, FPOIInstance>& GetInstances() const { return Instances; }
	TArray<FPOIInstance> GetInstancesArray() const;

	/** All registered POIs, for debug and UI. */
	UFUNCTION(BlueprintPure, Category = "POI")
	TArray<FPOIInstance> GetAllPOIs() const { return GetInstancesArray(); }

	/** POI whose pad (plus feather) contains the location, or null. */
	FPOIInstance* FindInstanceAtLocation(const FVector& WorldLocation) const;

	/** Blueprint-friendly query. */
	UFUNCTION(BlueprintPure, Category = "POI")
	bool GetPOIAtLocation(const FVector& WorldLocation, FPOIInstance& OutInstance) const;

	UFUNCTION(BlueprintPure, Category = "POI")
	int32 GetInstanceCountInChunk(const FChunkCoord& Coord) const;

	void GetInstancesInChunk(const FChunkCoord& Coord, TArray<FPOIInstance>& OutInstances) const;

	/**
	 * Take the one-time loot from a chapel container at a world voxel.
	 *
	 * Items go to the player's quick slots; overflow spawns pickups. An evidence container
	 * with no authored block contents grants XP instead. The container id is added to the POI
	 * record's LootedContainers, so it cannot be taken twice and survives save/load.
	 */
	UFUNCTION(BlueprintCallable, Category = "POI")
	bool TryLootContainerAtVoxel(
		const FIntVector& Voxel,
		AActor* Player,
		FName& OutContainerId,
		TArray<FPOIItemStack>& OutLoot);

	/**
	 * Read a container's authored contents without looting it. False when the voxel is not an
	 * authored container or the container was already looted.
	 */
	UFUNCTION(BlueprintCallable, Category = "POI")
	bool GetContainerContentsAtVoxel(
		const FIntVector& Voxel,
		FName& OutContainerId,
		TArray<FPOIItemStack>& OutContents);

	/**
	 * Take one remaining stack from a container by index. The remaining state is updated and
	 * persisted; the container becomes looted when the last stack is taken.
	 */
	UFUNCTION(BlueprintCallable, Category = "POI")
	bool TakeContainerStackAtVoxel(
		const FIntVector& Voxel,
		AActor* Player,
		int32 StackIndex,
		FName& OutContainerId,
		FPOIItemStack& OutTaken,
		int32& OutRemainingStacks);

	/** Run one nest activation/count pass. Called by the timer and by tests. */
	void UpdateNests(AWorldGenerator* WorldGenerator);

	/** Run one nightly convergence pass. Public for tests and debug. */
	void UpdateConvergence(AWorldGenerator* WorldGenerator);

private:
	void StartNestTimer();
	void StopNestTimer();
	void OnNestTimer();
	void RebuildChunkIndex();
	void IndexInstance(const FPOIInstance& Instance, AWorldGenerator* WorldGenerator);
	int32 CountNestAngels(const FPOIInstance& Instance) const;
	void SpawnNestAngels(FPOIInstance& Instance, AWorldGenerator* WorldGenerator);
	AWorldGenerator* ResolveWorldGenerator();

	/** Resolve the POI instance and authored container at a voxel; copies the spec by value. */
	bool ResolveContainerAtVoxel(
		const FIntVector& Voxel,
		FPOIInstance*& OutInstance,
		FPOIContainerSpec& OutSpec,
		FVector& OutCenter,
		float& OutBlockScale,
		AWorldGenerator*& OutGenerator);

	FPOIContainerState* FindOrCreateContainerState(
		FPOIInstance& Instance,
		const FPOIContainerSpec& Spec);

	void DeliverContainerStack(
		AActor* Player,
		AWorldGenerator* WorldGenerator,
		const FPOIItemStack& Stack,
		const FVector& Center,
		float BlockScale);

	TMap<FIntPoint, FPOIInstance> Instances;
	TMap<FChunkCoord, TSet<FIntPoint>> ChunkIndex;
	TWeakObjectPtr<AWorldGenerator> CachedWorldGenerator;
	FTimerHandle NestTimerHandle;

	/** Convergence state: one transition spawn per night, counted by tag on reload. */
	bool bWasNight = false;
	int32 LastConvergenceNight = INDEX_NONE;
	TArray<TWeakObjectPtr<class AMobCharacter>> ConvergenceAngels;
};
