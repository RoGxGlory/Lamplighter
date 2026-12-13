#pragma once

#include "CoreMinimal.h"
#include "VoxelDataTypes.h"
#include "Engine/DataTable.h"
#include "Math/RandomStream.h"
#include "MobTypes.generated.h"

class AMobCharacter;

/**
 * Hostile mob type identifiers.
 */
UENUM(BlueprintType)
enum class EMobType : uint8
{
	/** Replaces the Zombie: heavy boulder construct, slow melee bruiser. */
	RockElemental = 0 UMETA(DisplayName = "Rock Elemental"),
	/** Replaces the Skeleton: floating eye surrounded by orbiting stones, laser attacker. */
	EyeElemental  = 1 UMETA(DisplayName = "Eye Elemental"),
	Spider        = 2 UMETA(DisplayName = "Spider"),
	Creeper       = 3 UMETA(DisplayName = "Creeper"),
	WeepingAngel  = 4 UMETA(DisplayName = "Weeping Angel")
};

/** Broad spawning category. Caps and placement rules are evaluated per category. */
UENUM(BlueprintType)
enum class EMobSpawnCategory : uint8
{
	Monster  = 0 UMETA(DisplayName = "Monster"),
	Creature = 1 UMETA(DisplayName = "Creature"),
	Ambient  = 2 UMETA(DisplayName = "Ambient"),
	Water    = 3 UMETA(DisplayName = "Water")
};

/**
 * AI behavior state for the mob state machine.
 */
UENUM(BlueprintType)
enum class EMobAIState : uint8
{
	Idle      = 0 UMETA(DisplayName = "Idle"),
	Wander    = 1 UMETA(DisplayName = "Wander"),
	Chase     = 2 UMETA(DisplayName = "Chase"),
	Attack    = 3 UMETA(DisplayName = "Attack"),
	Flee      = 4 UMETA(DisplayName = "Flee"),
	Explode   = 5 UMETA(DisplayName = "Explode (Creeper)")
};

/**
 * Single item drop entry for a mob's loot table.
 */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FMobDropEntry
{
	GENERATED_BODY()

	/** Block/Item ID to drop */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Drop")
	uint8 BlockID = 0;

	/** Minimum drop count */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Drop")
	int32 MinCount = 0;

	/** Maximum drop count */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Drop")
	int32 MaxCount = 1;

	/** Drop chance [0.0 - 1.0], 1.0 = always drops */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Drop")
	float DropChance = 1.0f;
};

/**
 * Complete definition of a mob type's stats, behavior flags, and drop table.
 */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FMobDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob")
	EMobType MobType = EMobType::RockElemental;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Spawning")
	EMobSpawnCategory SpawnCategory = EMobSpawnCategory::Monster;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	float MaxHealth = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	float AttackDamage = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	float Armor = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	float MaxStamina = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	float MoveSpeed = 200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	float AttackRange = 150.0f; // In Unreal units (1.5 blocks)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	float AttackCooldown = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	float DetectionRange = 1600.0f; // 16 blocks

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Stats")
	int32 XPDrop = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	bool bBurnsInSunlight = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	bool bCanClimbWalls = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	bool bIsRanged = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	bool bExplodes = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	float ExplosionFuseTime = 1.5f;

	/** Contact kills the player outright instead of applying ordinary damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	bool bInstantKillOnContact = false;

	/** Ignores damage until a world-level rule explicitly clears the flag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	bool bInvulnerable = false;

	/** POI bosses, named mobs and Angels never soft-despawn when far from players. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	bool bPersistent = false;

	/** Specialized C++ behavior owns movement and decisions instead of the generic goal scheduler. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Behavior")
	bool bUseCustomBehavior = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Drops")
	TArray<FMobDropEntry> Drops;

/** Create a default mob definition for a given type */
	static FMobDefinition GetDefaultDefinition(EMobType Type)
	{
		FMobDefinition Def;
		Def.MobType = Type;

		switch (Type)
		{
		case EMobType::RockElemental:
			// Slow, heavy melee bruiser. Armor makes it resistant to chip damage.
			Def.MaxHealth = 40.0f;
			Def.AttackDamage = 5.0f;
			Def.Armor = 4.0f;
			Def.MoveSpeed = 110.0f;
			Def.AttackRange = 190.0f;
			Def.AttackCooldown = 2.0f;
			Def.DetectionRange = 1600.0f;
			Def.XPDrop = 8;
			Def.bBurnsInSunlight = false;
			// Drops: cobblestone shards (BlockID 3) and a rare iron core (BlockID 7).
			Def.Drops.Add({3, 2, 4, 1.0f});
			Def.Drops.Add({7, 1, 1, 0.15f});
			break;

		case EMobType::EyeElemental:
			// Floating laser artillery. Movement, hover, orbit and attack are custom
			// (AEyeElementalCharacter); the generic scheduler is skipped.
			Def.MaxHealth = 30.0f;
			// Halved from 3.0: the beam ticks repeatedly and must not delete a player who
			// cannot dodge it in a corridor.
			Def.AttackDamage = 1.5f;
			Def.Armor = 2.0f;
			Def.MoveSpeed = 140.0f;
			Def.AttackRange = 2400.0f;
			Def.AttackCooldown = 3.0f;
			Def.DetectionRange = 3200.0f;
			Def.XPDrop = 12;
			Def.bBurnsInSunlight = false;
			Def.bIsRanged = true;
			Def.bUseCustomBehavior = true;
			// Drops: stone shell (BlockID 3) and a rare emerald eye crystal (BlockID 13).
			Def.Drops.Add({3, 1, 2, 1.0f});
			Def.Drops.Add({13, 1, 1, 0.4f});
			break;

		case EMobType::Spider:
			Def.MaxHealth = 16.0f;
			Def.AttackDamage = 2.0f;
			Def.MoveSpeed = 300.0f;
			Def.AttackRange = 150.0f;
			Def.DetectionRange = 1600.0f;
			Def.XPDrop = 5;
			Def.bBurnsInSunlight = false; // Spiders don't burn!
			Def.bCanClimbWalls = true;
			// Drops: String (using Leaves as placeholder), Spider Eye
			Def.Drops.Add({17, 0, 2, 0.75f});
			break;

		case EMobType::Creeper:
			Def.MaxHealth = 20.0f;
			Def.AttackDamage = 0.0f; // Damage is from explosion
			Def.MoveSpeed = 250.0f;
			Def.AttackRange = 300.0f; // 3 blocks triggers fuse
			Def.DetectionRange = 1600.0f;
			Def.XPDrop = 5;
			Def.bBurnsInSunlight = false; // Creepers don't burn!
			Def.bExplodes = true;
			Def.ExplosionFuseTime = 1.5f;
			// Drops: Gunpowder (using Sand as placeholder)
			Def.Drops.Add({18, 0, 2, 0.66f});
			break;

		case EMobType::WeepingAngel:
			Def.MaxHealth = 9999.0f;
			Def.AttackDamage = 0.0f; // Contact kill is handled by the Angel component.
			Def.Armor = 20.0f;
			Def.MoveSpeed = 650.0f;
			Def.AttackRange = 150.0f;
			Def.DetectionRange = 2500.0f;
			Def.XPDrop = 0;
			Def.bBurnsInSunlight = false;
			Def.bInstantKillOnContact = true;
			Def.bInvulnerable = true;
			Def.bPersistent = true;
			Def.bUseCustomBehavior = true;
			break;
		}

		return Def;
	}
};

/**
 * DataTable row for DT_Mobs: maps an EMobType to its Blueprint mob class.
 * Mesh, ABP, stats and loot are carried by the Blueprint CDO / FMobDefinition.
 */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FMobTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob")
	EMobType MobType = EMobType::RockElemental;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob")
	TSubclassOf<AMobCharacter> MobClass;
};

/**
 * Day/night ecology rules shared by the spawner, the mob AI and automation tests.
 *
 * Rock Elementals and Spiders are neutral during the day and only turn hostile at night.
 * Eye Elementals are night-only spawns. All other mobs keep their existing behaviour.
 */
namespace LamplighterMobRules
{
	FORCEINLINE bool IsDayNeutral(const EMobType Type)
	{
		return Type == EMobType::RockElemental || Type == EMobType::Spider;
	}

	FORCEINLINE bool IsAggressive(const EMobType Type, const bool bIsNight)
	{
		return !IsDayNeutral(Type) || bIsNight;
	}

	FORCEINLINE bool IsAggressiveOrProvoked(
		const EMobType Type,
		const bool bIsNight,
		const bool bProvoked)
	{
		return bProvoked || IsAggressive(Type, bIsNight);
	}

	FORCEINLINE bool IsNightOnlySpawn(const EMobType Type)
	{
		return Type == EMobType::EyeElemental;
	}

	FORCEINLINE bool IsSpawnAllowed(const EMobType Type, const bool bIsNight)
	{
		return !IsNightOnlySpawn(Type) || bIsNight;
	}
}

/** Weighted mob type entry used by natural spawning. */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FMobSpawnWeight
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning")
	EMobType MobType = EMobType::RockElemental;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "0.0"))
	float Weight = 1.0f;
};

/**
 * Design-time rules for one spawning category.
 *
 * Caps are evaluated in this order: global MaxMobCap, category MaxMobs, then per-player local cap.
 * Defaults follow the current hostile ecology; passive categories can be added without changing
 * the spawner code.
 */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FMobSpawnCategorySettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning")
	EMobSpawnCategory Category = EMobSpawnCategory::Monster;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "0"))
	int32 MaxMobs = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "0"))
	int32 LocalCap = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "1.0"))
	float LocalCapRadiusBlocks = 64.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "0"))
	int32 SpawnAttemptsPerCycle = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "1"))
	int32 GroupSizeMin = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "1"))
	int32 GroupSizeMax = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "0", ClampMax = "15"))
	int32 MinLightLevel = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning", meta = (ClampMin = "0", ClampMax = "15"))
	int32 MaxLightLevel = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawning")
	TArray<FMobSpawnWeight> TypeWeights;
};

/** Pure cap decision shared by runtime spawning and tests. */
namespace MobSpawnLimits
{
	FORCEINLINE bool CanSpawnAnother(
		const int32 TotalMobs,
		const int32 CategoryMobs,
		const int32 LocalCategoryMobs,
		const int32 GlobalCap,
		const FMobSpawnCategorySettings& Settings)
	{
		return TotalMobs < GlobalCap
			&& CategoryMobs < Settings.MaxMobs
			&& LocalCategoryMobs < Settings.LocalCap;
	}
}

/**
 * Deterministic random stream for one natural-spawn cycle.
 *
 * The seed combines world seed, authoritative simulation tick, cycle index, and player index.
 * Workers are not involved; this is plain Game Thread value state.
 */
struct LAMPLIGHTER_API FMobSpawnCycleRandom
{
	FRandomStream Stream;

	static int32 MakeSeed(
		const int32 WorldSeed,
		const uint64 SimulationTick,
		const uint32 CycleIndex,
		const int32 PlayerIndex)
	{
		const uint32 Seed = HashCombineFast(
			HashCombineFast(GetTypeHash(WorldSeed), GetTypeHash(SimulationTick)),
			HashCombineFast(GetTypeHash(CycleIndex), GetTypeHash(PlayerIndex)));
		return static_cast<int32>(Seed);
	}

	void Initialize(
		const int32 WorldSeed,
		const uint64 SimulationTick,
		const uint32 CycleIndex,
		const int32 PlayerIndex)
	{
		Stream.Initialize(MakeSeed(WorldSeed, SimulationTick, CycleIndex, PlayerIndex));
	}

	EMobType PickWeightedType(const TArray<FMobSpawnWeight>& Weights)
	{
		float TotalWeight = 0.0f;
		for (const FMobSpawnWeight& Entry : Weights)
		{
			TotalWeight += FMath::Max(Entry.Weight, 0.0f);
		}
		if (TotalWeight <= 0.0f)
		{
			return EMobType::RockElemental;
		}

		float Roll = Stream.FRandRange(0.0f, TotalWeight);
		for (const FMobSpawnWeight& Entry : Weights)
		{
			const float Weight = FMath::Max(Entry.Weight, 0.0f);
			if (Weight <= 0.0f)
			{
				continue;
			}
			Roll -= Weight;
			if (Roll <= 0.0f)
			{
				return Entry.MobType;
			}
		}

		for (int32 Index = Weights.Num() - 1; Index >= 0; --Index)
		{
			if (Weights[Index].Weight > 0.0f)
			{
				return Weights[Index].MobType;
			}
		}
		return EMobType::RockElemental;
	}

	int32 PickGroupSize(const FMobSpawnCategorySettings& Settings)
	{
		const int32 MinSize = FMath::Max(Settings.GroupSizeMin, 1);
		const int32 MaxSize = FMath::Max(Settings.GroupSizeMax, MinSize);
		return Stream.RandRange(MinSize, MaxSize);
	}

	float PickAngleRadians()
	{
		return Stream.FRandRange(0.0f, 2.0f * PI);
	}

	float PickDistance(const float MinDistance, const float MaxDistance)
	{
		return Stream.FRandRange(MinDistance, FMath::Max(MaxDistance, MinDistance));
	}

	float PickYawDegrees()
	{
		return Stream.FRandRange(0.0f, 360.0f);
	}

	int32 PickJitter(const int32 RadiusBlocks)
	{
		return RadiusBlocks > 0 ? Stream.RandRange(-RadiusBlocks, RadiusBlocks) : 0;
	}
};
