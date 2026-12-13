#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MobTypes.h"
#include "Misc/Optional.h"
#include "MobSpawnerSystem.generated.h"

class AWorldGenerator;
class AMobCharacter;
class UDayNightCycleSystem;
class UDataTable;

/**
 * UMobSpawnerSystem
 *
 * Manages hostile mob spawning and despawning around the player.
 *
 * Spawn rules:
 * - Per-category caps plus a per-player local cap.
 * - Deterministic RNG derived from world seed, simulation tick, cycle, and player index.
 * - Loaded-chunk surface scan with headroom validation; no predicted-height spawns.
 * - Light range, torch proximity, distance band, group size, and weighted type table.
 * - Despawn beyond the hard distance.
 * - Spawn cycle: every 2 seconds, bounded attempts scaled by weather.
 */
UCLASS(BlueprintType, Blueprintable, ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class LAMPLIGHTER_API UMobSpawnerSystem : public UActorComponent
{
	GENERATED_BODY()

public:
	UMobSpawnerSystem();

	/** Maximum hostile mobs allowed within range */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	int32 MaxMobCap = 20;

	/** Minimum spawn distance from player (in Unreal units) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	float MinSpawnDistance = 2400.0f; // 24 blocks

	/** Maximum spawn distance from player (in Unreal units) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	float MaxSpawnDistance = 12800.0f; // 128 blocks

	/** Distance beyond which mobs despawn */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	float DespawnDistance = 12800.0f; // 128 blocks

	/** Seconds between spawn attempts */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	float SpawnInterval = 2.0f;

	/** Torch light radius in blocks (mobs won't spawn within this range of a torch) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	int32 TorchLightRadius = 5;

	/** Whether spawning is enabled */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	bool bSpawningEnabled = true;

	/**
	 * Spawn single mobs at independent random positions around the player instead of clumping
	 * 1-4 mobs around one anchor. The default is on: the world should feel populated, not dotted
	 * with identical packs.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	bool bSoloSpawnDistribution = true;

	/** Category processed by this spawner. Additional categories can be added later. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	EMobSpawnCategory ActiveSpawnCategory = EMobSpawnCategory::Monster;

	/** Data-driven rules and weighted type table per category. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Settings")
	TArray<FMobSpawnCategorySettings> CategorySettings;

	/** Reference to world generator */
	UPROPERTY()
	TWeakObjectPtr<AWorldGenerator> WorldGenerator;

	/** Cached day/night cycle (for weather multipliers) */
	UPROPERTY()
	TWeakObjectPtr<UDayNightCycleSystem> DayNightCycle;

	// ==================== QUERIES ====================

	/** Returns the count of currently alive hostile mobs */
	UFUNCTION(BlueprintPure, Category = "MobSpawner")
	int32 GetActiveMobCount() const { return ActiveMobs.Num(); }

	/** Count living mobs of a category within a horizontal radius of a world location. */
	UFUNCTION(BlueprintPure, Category = "MobSpawner")
	int32 GetActiveMobCountInCategory(
		EMobSpawnCategory Category,
		const FVector& Center,
		float RadiusBlocks) const;

	/** Calculates light level at a voxel position (0=pitch dark, 15=full sunlight) */
	UFUNCTION(BlueprintPure, Category = "MobSpawner")
	int32 CalculateLightLevel(const FIntVector& VoxelPos) const;

	/** True for blocks a mob may stand on. Excludes water, foliage, glass, bedrock, and props. */
	UFUNCTION(BlueprintPure, Category = "MobSpawner")
	static bool IsSpawnableFloorBlock(uint8 BlockID);

	/** Weighted table filtered for the current day/night ecology (Eye Elementals are night-only). */
	static TArray<FMobSpawnWeight> BuildAllowedTypeWeights(
		const TArray<FMobSpawnWeight>& Weights,
		bool bIsNight);

	/** Exposed for testing. */
	bool IsValidSpawnSurface(int32 VoxelX, int32 VoxelY, int32 VoxelZ) const;
	bool HasNearbyTorch(int32 VoxelX, int32 VoxelY, int32 VoxelZ) const;

	/** Class map: EMobType -> Blueprint mob class (BP_Mob_*). Populated by designer or DT_Mobs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Classes")
	TMap<EMobType, TSubclassOf<AMobCharacter>> MobClasses;

	/** Optional DataTable (DT_Mobs) resolving EMobType -> MobClass/mesh/ABP/stats/loot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MobSpawner|Classes")
	TObjectPtr<UDataTable> MobDataTable;

	/** Force spawn a mob from its Blueprint class at a location */
	UFUNCTION(BlueprintCallable, Category = "MobSpawner")
	AMobCharacter* SpawnMob(TSubclassOf<AMobCharacter> MobClass, const FVector& Location);

	/** Legacy: spawn by EMobType, resolves class from MobClasses (falls back to base). */
	UFUNCTION(BlueprintCallable, Category = "MobSpawner", meta=(DeprecatedFunction, DeprecationMessage="Use SpawnMob(TSubclassOf<AMobCharacter>)"))
	AMobCharacter* SpawnMobByType(EMobType MobType, const FVector& Location);

	/**
	 * Snap a freshly spawned or restored mob onto the floor below the requested point and
	 * step it up until its capsule no longer overlaps geometry. Returns false if no safe
	 * spot exists. Also used when an entity record is reactivated from save data.
	 */
	bool PlaceMobOnFloor(AMobCharacter* Mob, const FVector& RequestedLocation) const;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY()
	TArray<TWeakObjectPtr<AMobCharacter>> ActiveMobs;

	float SpawnTimer = 0.0f;
	float ControllerCheckTimer = 0.0f;
	uint32 SpawnCycleIndex = 0;
	FMobSpawnCycleRandom SpawnRandom;

	/** Main spawn loop — find valid positions and spawn groups. */
	void ProcessSpawnCycle();

	/** Remove dead or despawned mobs from tracking. */
	void CleanupMobs();

	/** Give every non-custom mob a controller; restored/placed mobs may lack one. */
	void EnsureMobControllers();

	/** Despawn mobs too far from the player. */
	void ProcessDespawn(const FVector& PlayerLocation);

	/** Resolve the settings row for a category, or null. */
	const FMobSpawnCategorySettings* FindSpawnSettings(EMobSpawnCategory Category) const;

	/** Find an anchor position in the configured distance band around the player. */
	bool FindValidSpawnPosition(
		const FVector& PlayerLocation,
		const FMobSpawnCategorySettings& Settings,
		FVector& OutSpawnPosition);

	/** Try a jittered column around an already validated anchor. */
	bool FindSpawnPositionNear(
		const FVector& Anchor,
		const FMobSpawnCategorySettings& Settings,
		FVector& OutSpawnPosition);

	/** Scan a loaded column for a standable floor with two air blocks above. */
	bool FindSpawnSurfaceZ(int32 VoxelX, int32 VoxelY, int32& OutSurfaceZ) const;

	/** Validate a column and convert its voxel surface to a world-space spawn location. */
	bool ResolveSpawnColumn(
		int32 VoxelX,
		int32 VoxelY,
		const FMobSpawnCategorySettings& Settings,
		FVector& OutSpawnPosition) const;

	/** Pick a type from the category weight table using the cycle RNG. */
	EMobType PickMobTypeForCategory(const FMobSpawnCategorySettings& Settings);

	/** Spawn implementation with an explicit deterministic yaw. */
	AMobCharacter* SpawnMobWithYaw(
		TSubclassOf<AMobCharacter> MobClass,
		const FVector& Location,
		float YawDegrees,
		TOptional<EMobType> TypeOverride = {});
};
