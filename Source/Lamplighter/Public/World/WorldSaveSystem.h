// LAMPLIGHTER - versioned world save format.

#pragma once

#include "CoreMinimal.h"
#include "World/POITypes.h"

/**
 * One quick-slot entry inside a world save.
 *
 * Kept as a plain value type instead of FQuickSlotData so the save format does not depend on
 * the inventory widget layer. The converter lives in the world save implementation.
 */
/** One tracked battery: world voxel and stored charge in seconds (v4+). */
struct LAMPLIGHTER_API FSavedBattery
{
	FIntVector Voxel = FIntVector::ZeroValue;
	float Charge = 0.0f;
};

/** Item-mode furnace state (v6+). The single global furnace is empty in older saves. */
struct LAMPLIGHTER_API FSavedItemFurnace
{
	int32 InputID = 0;
	int32 InputCount = 0;
	int32 FuelID = 0;
	int32 FuelCount = 0;
	int32 OutputID = 0;
	int32 OutputCount = 0;
	float BurnRemaining = 0.0f;
	float CookProgress = 0.0f;
};

/** One placed furnace state (v7+), keyed by its world voxel. */
struct LAMPLIGHTER_API FSavedItemFurnaceRecord
{
	FIntVector Voxel = FIntVector::ZeroValue;
	FSavedItemFurnace State;
};

struct LAMPLIGHTER_API FSavedQuickSlot
{
	/** Stable item id (v3+). */
	int32 ItemID = 0;

	/** Legacy block id, still filled for v2 readers and the inventory converter. */
	uint8 BlockID = 0;
	int32 ItemCount = 0;
	int32 MaxStackSize = 64;
};

/**
 * Everything the game needs to resume a world, excluding chunks and entity records which have
 * their own files.
 *
 * The struct is plain data on purpose: it can be encoded and decoded without a UObject, so the
 * round-trip can be unit-tested and the format can later move to a worker thread.
 */
struct LAMPLIGHTER_API FWorldSaveData
{
	FString WorldName = TEXT("Maison de verre");
	int32 WorldSeed = 0;

	bool bHasPlayerState = false;
	FVector PlayerLocation = FVector::ZeroVector;
	FRotator PlayerRotation = FRotator::ZeroRotator;

	float Health = 20.0f;
	float Stamina = 100.0f;
	float Armor = 0.0f;
	int32 CurrentXP = 0;
	int32 Level = 0;
	int32 XPToNextLevel = 7;
	uint8 ToolTier = 0;

	float TimeOfDay = 0.25f;
	int32 DayCount = 0;
	int32 CurrentWeather = 0;
	int32 TargetWeather = 0;
	float WeatherTransitionAlpha = 1.0f;
	float WeatherTimeRemaining = 300.0f;

	/** Up to UQuickSlotsInventorySystem::NUM_QUICK_SLOTS entries; missing slots are empty. */
	TArray<FSavedQuickSlot> QuickSlots;

	/** POI instance records. Geometry is regenerated; only these small records are stored. */
	TArray<FPOIInstance> POIs;

	/** Battery charge states (v4+). Missing entries start empty. */
	TArray<FSavedBattery> Batteries;

	/** Item-mode furnace contents and timers (v6+). */
	FSavedItemFurnace ItemFurnace;

	/** Per-voxel placed furnace states (v7+). */
	TArray<FSavedItemFurnaceRecord> Furnaces;
};

/**
 * Versioned, atomic world-state persistence.
 *
 * File layout, version 3:
 *   uint32 Magic 'LAMP' | int32 Version | FString WorldName (length-prefixed UTF-8) |
 *   int32 Seed | uint8 HasPlayerState | FVector Location | FRotator Rotation |
 *   float Health | float Stamina | float Armor | int32 XP | int32 Level | int32 XPToNextLevel |
 *   uint8 ToolTier | float TimeOfDay | int32 DayCount | int32 CurrentWeather |
 *   int32 TargetWeather | float TransitionAlpha | float TimeRemaining |
 *   int32 SlotCount | SlotCount * (int32 ItemID, int32 Count, int32 MaxStack) |
 *   int32 POICount | POICount * (region, type, pad, nest id, nest state, anchors, looted ids,
 *                                container states) |
 *   int32 BatteryCount | BatteryCount * (int32 X, Y, Z, float Charge) |
 *   int32 InputID | int32 InputCount | int32 FuelID | int32 FuelCount |
 *   int32 OutputID | int32 OutputCount | float BurnRemaining | float CookProgress |
 *   int32 FurnaceCount | FurnaceCount * (int32 X, Y, Z, 8 state fields)
 *
 * Version 1 (no POI section), version 2 (uint8 BlockID per slot), version 3 (int32 ItemID),
 * version 4 (batteries), version 5 (container states) and version 6 (global item furnace) are
 * still readable; version 7 adds the per-voxel placed-furnace records.
 *
 * Writes go to `World.dat.tmp` and are moved over `World.dat` only after the full encode
 * succeeded. A truncated or corrupted file is rejected as a whole and never partially applied.
 */
namespace LamplighterSave
{
	/** Current on-disk schema version. Bump when the layout changes. */
	inline constexpr int32 WorldSaveVersion = 7;

	/** Oldest schema still readable (v1 has no POI section). */
	inline constexpr int32 MinWorldSaveVersion = 1;

	/** Maximum accepted world-name length in UTF-8 bytes. */
	inline constexpr int32 MaxWorldNameBytes = 256;

	/** Maximum accepted quick-slot entries in a save file. */
	inline constexpr int32 MaxSavedQuickSlots = 64;

	/** Maximum accepted battery entries in a save file. */
	inline constexpr int32 MaxSavedBatteries = 4096;

	/** Maximum accepted container-state entries per POI. */
	inline constexpr int32 MaxSavedContainerStates = 64;

	/** Maximum accepted remaining stacks per container. */
	inline constexpr int32 MaxSavedContainerStacks = 32;

	/** Maximum accepted item count per furnace slot. */
	inline constexpr int32 MaxItemFurnaceCount = 64;

	/** Maximum accepted furnace burn/cook timer. */
	inline constexpr float MaxItemFurnaceTimer = 600.0f;

	/** Maximum accepted per-voxel furnace records in a save file. */
	inline constexpr int32 MaxSavedFurnaces = 4096;

	/** Absolute path of `World.dat` inside a world directory. */
	LAMPLIGHTER_API FString GetWorldSaveFilePath(const FString& WorldDirectory);

	/** True when `World.dat` exists in the directory. */
	LAMPLIGHTER_API bool HasWorldSave(const FString& WorldDirectory);

	/** Encode and atomically write the world state. Returns false and fills OutError on failure. */
	LAMPLIGHTER_API bool SaveWorldState(
		const FString& WorldDirectory,
		const FWorldSaveData& Data,
		FString& OutError);

	/**
	 * Read and validate a world state. Returns false when the file is absent, truncated, has a
	 * bad magic/version, or carries out-of-range values; OutData is untouched in that case.
	 */
	LAMPLIGHTER_API bool LoadWorldState(
		const FString& WorldDirectory,
		FWorldSaveData& OutData,
		FString& OutError);

	/** Read only the identity fields needed by the title screen. */
	LAMPLIGHTER_API bool ReadWorldSummary(
		const FString& WorldDirectory,
		FString& OutWorldName,
		int32& OutSeed);

	/**
	 * Most recently written world directory under Saved/SaveGames, or an empty string.
	 * Directories without a world save or any legacy chunk/entity file are ignored.
	 * An explicit SaveRoot is used by tests; gameplay passes the default root.
	 */
	LAMPLIGHTER_API FString FindLatestWorldDirectory(const FString& SaveRoot = FString());

	/** Root directory that holds every world folder. */
	LAMPLIGHTER_API FString GetSaveRootDirectory();
}
