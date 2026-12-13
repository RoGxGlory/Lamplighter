// LAMPLIGHTER - authored POI types and value-only layout data.

#pragma once

#include "CoreMinimal.h"
#include "POITypes.generated.h"

/** Authored POI families. Only Chapel is implemented in POI-02; the enum reserves the rest. */
UENUM(BlueprintType)
enum class EPOIType : uint8
{
	None      = 0 UMETA(DisplayName = "None"),
	Chapel    = 1 UMETA(DisplayName = "Abandoned Chapel")
};

/** One authored block in a POI layout. Air blocks are explicit so doors/crypts can carve. */
struct LAMPLIGHTER_API FPOIBlock
{
	FIntVector Voxel = FIntVector::ZeroValue;
	uint8 BlockID = 0;
};

/** One Angel spawn anchor inside a POI. Never placed in the entrance module. */
struct LAMPLIGHTER_API FPOIAngelAnchor
{
	FName Id;
	FIntVector Voxel = FIntVector::ZeroValue;
};

USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FPOIItemStack
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	uint8 BlockID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	int32 Count = 0;
};

/** Authored container location and default contents. Container state lives in FPOIInstance. */
struct LAMPLIGHTER_API FPOIContainerSpec
{
	FName Id;
	FIntVector Voxel = FIntVector::ZeroValue;
	TArray<FPOIItemStack> DefaultContents;
};

/** Remaining stacks of one opened container (v5+); defaults are generated on first open. */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FPOIContainerState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	FName Id;

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	TArray<FPOIItemStack> Remaining;
};

namespace LamplighterPOI
{
	/**
	 * Move one non-empty remaining stack out of a container state.
	 * Pure: no world, no player, no item grant. Returns false for an invalid index or an
	 * empty/zero stack, and leaves the state untouched in that case.
	 */
	LAMPLIGHTER_API bool TakeContainerStack(
		FPOIContainerState& State,
		int32 StackIndex,
		FPOIItemStack& OutTaken);
}

/**
 * Deterministic, value-only layout for one region.
 *
 * Built from the world seed and the terrain height/biome samplers. It contains no UObject and
 * no mutable shared state, so it can be produced on a generation worker and stamped into a
 * chunk without touching the subsystem.
 */
struct LAMPLIGHTER_API FPOILayout
{
	EPOIType Type = EPOIType::None;
	FIntPoint RegionCoord = FIntPoint::ZeroValue;

	/** World voxel of the south-west pad corner at pad height. */
	FIntVector PadOrigin = FIntVector::ZeroValue;

	/** Pad surface height in world voxels. */
	int32 PadZ = 0;

	/** Authored footprint, in blocks. */
	int32 Footprint = 32;

	/** Feather band outside the pad, in blocks. */
	int32 Feather = 3;

	TArray<FPOIBlock> Blocks;
	TArray<FPOIAngelAnchor> AngelAnchors;
	TArray<FPOIContainerSpec> Containers;

	bool IsValid() const { return Type != EPOIType::None; }
	FIntVector Center() const { return PadOrigin + FIntVector(Footprint / 2, Footprint / 2, 0); }
};

/**
 * Persisted per-POI state. Geometry is regenerated from the seed; only this record is saved.
 */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FPOIInstance
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	FIntPoint RegionCoord = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	EPOIType Type = EPOIType::None;

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	FIntVector PadOrigin = FIntVector::ZeroValue;

	/** Stable id carried by every Angel record that belongs to this nest. */
	UPROPERTY(BlueprintReadOnly, Category = "POI")
	FName NestId;

	/** Angels that have not been killed yet. Starts at the chapel nest size (2). */
	UPROPERTY(BlueprintReadOnly, Category = "POI")
	int32 AngelNestRemaining = 0;

	/** True once the nest has spawned its initial Angels. */
	UPROPERTY(BlueprintReadOnly, Category = "POI")
	bool bNestSpawned = false;

	/** World voxels of the nest anchors, copied from the deterministic layout. */
	UPROPERTY(BlueprintReadOnly, Category = "POI")
	TArray<FIntVector> AngelAnchors;

	/** True when every nest Angel has been killed. */
	UPROPERTY(BlueprintReadOnly, Category = "POI")
	bool bNestCleared = false;

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	bool bDiscovered = false;

	UPROPERTY(BlueprintReadOnly, Category = "POI")
	bool bVillageLit = false;

	/** Container ids whose loot has already been taken. */
	UPROPERTY(BlueprintReadOnly, Category = "POI")
	TArray<FName> LootedContainers;

	/** Per-container remaining stacks for partially looted containers (v5+). */
	UPROPERTY(BlueprintReadOnly, Category = "POI")
	TArray<FPOIContainerState> ContainerStates;

	bool IsValid() const { return Type != EPOIType::None; }
};

namespace LamplighterPOI
{
	/** Number of Angels in a chapel nest (authored, GDD `weeping-angels.md` §3.8). */
	inline constexpr int32 ChapelNestSize = 2;

	/** Region grid and jitter from `poi-placement.md` §3.2. */
	inline constexpr int32 RegionSize = 1024;
	inline constexpr int32 Jitter = 192;

	/** Chapel footprint and landmark height. */
	inline constexpr int32 ChapelFootprint = 32;
	inline constexpr int32 ChapelFeather = 3;
	inline constexpr int32 ChapelLandmarkHeight = 22;
}
