#pragma once

#include "CoreMinimal.h"
#include "AI/MobGoalScheduler.h"
#include "AI/MobMemoryBank.h"
#include "AbilitySystemInterface.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameFramework/Character.h"
#include "Combat/DamageTypes.h"
#include "MobTypes.h"
#include "MobCharacter.generated.h"

class AWorldGenerator;
class UAbilitySystemComponent;
class UCharacterAttributeSet;
class UDayNightCycleSystem;
struct FOnAttributeChangeData;

/** Delegate fired when this mob dies */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMobDied, AMobCharacter*, Mob, AActor*, Killer);

/**
 * AMobCharacter
 *
 * Base character class for all hostile mobs (Rock Elemental, Eye Elemental, Spider, Creeper).
 * Handles health, damage, death drops, XP orb spawning, sunlight burning,
 * and spider wall climbing.
 */
UCLASS(BlueprintType, Blueprintable)
class LAMPLIGHTER_API AMobCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AMobCharacter();

	/** GAS access for abilities, effects, and UI. */
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintPure, Category = "Mob|GAS")
	UCharacterAttributeSet* GetCharacterAttributeSet() const { return AttributeSet; }

	// ==================== MOB IDENTITY ====================

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob")
	EMobType MobType = EMobType::RockElemental;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob")
	FMobDefinition MobDefinition;

	/** Stable id of the POI nest this mob belongs to (empty for natural spawns). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|Nest")
	FName NestId;

	/** Region of the POI nest this mob belongs to. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|Nest")
	FIntPoint POIRegion = FIntPoint::ZeroValue;

	/**
	 * Yaw applied to the inherited mesh so its authored forward axis matches the actor's +X.
	 * The current Blender mob exports face +Y, hence the -90 default.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Visual")
	float MeshYawOffsetDegrees = -90.0f;

	/** Clear the invulnerable flag (used when the Source boss dies). */
	UFUNCTION(BlueprintCallable, Category = "Mob|Health")
	void SetInvulnerable(bool bNewInvulnerable);

	/** Stable persistent record id. Assigned by UEntityRecordSubsystem. */
	uint64 EntityId = 0;

	/** True when a deferred activation already assigned the id before BeginPlay. */
	bool bEntityIdAssigned = false;

	/** Set the authoritative health through GAS, with a non-GAS fallback for transient tests. */
	UFUNCTION(BlueprintCallable, Category = "Mob|Health")
	void SetHealthValue(float NewHealth);

	/** Returns the Patrix PBR texture paths (BaseColor, Normal, Specular) for this mob type */
	UFUNCTION(BlueprintPure, Category = "Mob|Visual")
	static void GetMobTexturePaths(EMobType InType, FString& OutBaseColor, FString& OutNormal, FString& OutSpecular);

	// ==================== STATE TREE / BEHAVIOR HELPERS (ADR-0009) ====================

	/** Perceived target resolved by AMobAIController (player). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|AI")
	TWeakObjectPtr<AActor> CurrentTarget;

	/** Enter patrol/wander state. */
	UFUNCTION(BlueprintCallable, Category = "Mob|AI")
	void StartPatrol();

	/** Move toward the given target. */
	UFUNCTION(BlueprintCallable, Category = "Mob|AI")
	void ChaseTarget(AActor* Target);

	/** Perform an attack on the target if cooldown allows. */
	UFUNCTION(BlueprintCallable, Category = "Mob|AI")
	void PerformAttack(AActor* Target);

	/** Flee away from a threat. */
	UFUNCTION(BlueprintCallable, Category = "Mob|AI")
	void FleeFrom(AActor* Threat);

	/** Begin creeper fuse toward target. */
	UFUNCTION(BlueprintCallable, Category = "Mob|AI")
	void StartFuse(AActor* Target);

	/** Cancel an in-progress fuse. */
	UFUNCTION(BlueprintCallable, Category = "Mob|AI")
	void CancelFuse();

	/** Tick an active fuse (radial damage + crater on completion). */
	UFUNCTION(BlueprintCallable, Category = "Mob|AI")
	void UpdateFuse(float DeltaTime, AActor* Target);

	/** Returns the perception target from the AIController. */
	UFUNCTION(BlueprintPure, Category = "Mob|AI")
	AActor* GetPerceptionTarget() const;

	// ==================== HEALTH ====================

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|Health")
	float CurrentHealth = 20.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|Health")
	bool bIsAlive = true;

	/** Last knockback impulse applied by a hit; useful for debugging and tests. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|Combat")
	FVector LastKnockbackVelocity = FVector::ZeroVector;

	/** POI bosses, named mobs and Angels never soft-despawn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Despawn")
	bool bPersistent = false;

	/** Seconds without a target and farther than SoftDespawnDistance from every player. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|Despawn")
	float NoActionTime = 0.0f;

	/** Soft-despawn radius in Unreal units (3200 = 32 blocks, Minecraft monster rule). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Despawn", meta = (ClampMin = "1600.0", ClampMax = "6400.0"))
	float SoftDespawnDistance = 3200.0f;

	/** No-action seconds before a natural mob may soft-despawn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|Despawn", meta = (ClampMin = "5.0", ClampMax = "300.0"))
	float SoftDespawnTime = 30.0f;

	/** Minecraft-style despawn decision, deterministic per entity/time. */
	static bool ShouldSoftDespawn(
		bool bInPersistent,
		float InNoActionTime,
		float DistanceToPlayer,
		float InSoftDespawnDistance,
		float InSoftDespawnTime,
		uint64 InEntityId);

	// ==================== AI STATE ====================

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|AI")
	EMobAIState CurrentAIState = EMobAIState::Idle;

	// ==================== ANIMATION (BlueprintReadOnly for ABP_Mob_Base) ====================

	/** Current horizontal movement speed (cm/s). Drives the ABP locomotion state machine. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|Animation")
	float Speed = 0.0f;

	/** True while the mob is falling. Drives jump/fall transitions in the ABP. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|Animation")
	bool bIsFalling = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|AI")
	float AttackCooldownTimer = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|AI")
	float ExplosionFuseTimer = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|AI")
	bool bFuseActive = false;

	// ==================== REFERENCES ====================

	UPROPERTY()
	TWeakObjectPtr<AWorldGenerator> WorldGenerator;

	// ==================== GAS ====================

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|GAS")
	TObjectPtr<UCharacterAttributeSet> AttributeSet;

	// ==================== EVENTS ====================

	UPROPERTY(BlueprintAssignable, Category = "Mob|Events")
	FOnMobDied OnMobDied;

	// ==================== FUNCTIONS ====================

	/** Initialize this mob with its type definition */
	UFUNCTION(BlueprintCallable, Category = "Mob")
	virtual void InitializeMob(EMobType InType, AWorldGenerator* InWorldGen);

#if WITH_EDITOR
	/**
	 * Keep a Blueprint CDO's serialized definition aligned with its MobType.
	 *
	 * Runtime InitializeMob always overwrites MobDefinition from the type, so a stale CDO only
	 * misleads the inspector. Doing it at CDO compilation also makes existing Blueprints correct
	 * the next time they are compiled, without a content-by-content manual pass.
	 */
	virtual void PostCDOCompiled(const FPostCDOCompiledContext& Context) override;
#endif

	/** True when the mob's type is allowed to target the player at the current time of day. */
	UFUNCTION(BlueprintPure, Category = "Mob|AI")
	bool IsAggressionAllowed() const;

	/** Default definition for a mob type. Authoring helper; runtime also uses it. */
	UFUNCTION(BlueprintPure, Category = "Mob|Definition")
	static FMobDefinition GetDefaultMobDefinition(EMobType InType);

	/**
	 * Rebuild MobDefinition from the current MobType.
	 *
	 * Blueprint CDOs keep serialized definition values from older builds, while the runtime
	 * overwrites them in InitializeMob. Calling this on a mob Blueprint CDO makes the inspector
	 * and the runtime agree without changing the actor's live stats.
	 */
	UFUNCTION(BlueprintCallable, Category = "Mob|Definition")
	void ResetMobDefinitionToDefault();

	/** Apply damage to this mob. Environmental sources can bypass armor. */
	UFUNCTION(BlueprintCallable, Category = "Mob|Health")
	float ApplyMobDamage(float DamageAmount, AActor* DamageSource = nullptr, bool bIgnoreArmor = false);

	/** Apply a typed damage event. Armor and poison lethality follow the category. */
	UFUNCTION(BlueprintCallable, Category = "Mob|Health")
	float ApplyMobDamageContext(const FDamageContext& Context);

	/** Apply or refresh a burning DOT through GAS. */
	UFUNCTION(BlueprintCallable, Category = "Mob|Health")
	bool ApplyBurning(float DurationSeconds = 4.0f, float DamagePerTick = 1.0f);

	/** Apply or refresh a poison DOT through GAS. Poison cannot kill. */
	UFUNCTION(BlueprintCallable, Category = "Mob|Health")
	bool ApplyPoison(float DurationSeconds = 6.0f, float DamagePerTick = 1.0f);

	/** Check if mob is exposed to sky (no block above) */
	UFUNCTION(BlueprintPure, Category = "Mob")
	bool IsExposedToSky() const;

	/** Get the day/night cycle system from the world generator */
	UDayNightCycleSystem* GetDayNightCycle() const;

	/** Weather-driven aggression multiplier applied to movement speed */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mob|AI")
	float WeatherAggressionMultiplier = 1.0f;

	/** How long an unrefreshed perception target stays in memory. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|AI|Perception", meta = (ClampMin = "0.5", ClampMax = "30.0"))
	float TargetMemorySeconds = 5.0f;

	/** Staggered perception refresh interval. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|AI|Perception", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float SensorIntervalSeconds = 0.2f;

	/** Idle time before a new wander goal becomes eligible. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|AI|Wander", meta = (ClampMin = "0.5", ClampMax = "30.0"))
	float WanderCooldownSeconds = 2.0f;

	/** Maximum duration of one wander goal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mob|AI|Wander", meta = (ClampMin = "0.5", ClampMax = "30.0"))
	float WanderDurationSeconds = 4.0f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

private:
	/** Apply MeshYawOffsetDegrees to the inherited skeletal mesh. */
	void ApplyMeshYawOffset();

	/** Align the mesh feet with the bottom of the collision capsule. */
	void ApplyMeshGroundOffset();

	/** Initialize the ASC, add the attribute set, and bind health changes. */
	void InitializeAbilitySystem();

	/** Apply the current FMobDefinition to the attribute set. */
	void InitializeGASAttributes();

	/** Update CurrentHealth and death state from the GAS health attribute. */
	void OnHealthAttributeChanged(const FOnAttributeChangeData& Data);

	/** Apply GAS move speed to the character movement component. */
	void OnMoveSpeedAttributeChanged(const FOnAttributeChangeData& Data);

	/** Compose the GAS base speed with the weather aggression multiplier. */
	void ApplyEffectiveMoveSpeed();

	/** True when the mob should currently burn in sunlight. */
	bool IsSunlightBurning() const;

	/** Apply or remove the sunlight burning DOT. */
	void UpdateSunlightBurnState();

	/** Active sunlight burning handle, removed when the mob leaves sunlight. */
	FActiveGameplayEffectHandle SunBurnHandle;

	/** Remove the record and destroy the actor without loot or XP. */
	void DespawnNaturally();

	/** Instigator captured while an instant effect resolves, so death keeps kill attribution. */
	TWeakObjectPtr<AActor> PendingDamageInstigator;

	/** Damage category captured alongside the instigator for the death event. */
	EDamageType PendingDamageType = EDamageType::Generic;

	bool bAbilitySystemInitialized = false;

	/** Game-time until a day-neutral mob remembers a hit and retaliates. */
	double ProvokedUntilSeconds = 0.0;

	bool IsProvoked() const;

	/** Handle sunlight burning (legacy per-frame; retained for compatibility) */
	void ProcessSunlightBurning(float DeltaTime);

	/** Timer-driven sunlight burn (1.0s cadence) */
	void ProcessSunlightBurningTimer();

	/** Timer-driven mob update (10 Hz): spider climb, AI, anim state */
	void MobUpdateTimer();

	/** Handle spider wall climbing */
	void ProcessSpiderClimbing(float DeltaTime);

	/** Native goal arbitration and behavior execution. */
	void TickAIStateMachine(float DeltaTime);

	/** Refresh target memory from Unreal perception, with a direct-distance fallback. */
	void RefreshTargetMemory(double NowSeconds);

	/** Build valid goal candidates from current memories and range. */
	void BuildGoalCandidates(
		AActor* Target,
		float DistanceToTarget,
		TArray<FMobGoalCandidate>& OutCandidates) const;

	/** One-time setup when the arbiter selects a different goal. */
	void HandleGoalChanged(EMobAIState NewGoal);

	/** Find the closest player pawn */
	APawn* FindClosestPlayer() const;

	/** Handle mob death: publish one death event, spawn drops and XP orbs. */
	void HandleDeath(AActor* Killer, EDamageType DamageType);

	/** Spawn item drops from mob's loot table */
	void SpawnDrops();

	/** Spawn XP orbs */
	void SpawnXPOrbs();

	/** Wander behavior */
	void ProcessWander(float DeltaTime);

	/** Chase behavior */
	void ProcessChase(float DeltaTime, AActor* Target);

	/** Build a bounded A* path to the target's feet. */
	bool BuildNavigationPath(const FVector& TargetFootLocation);

	/** Follow the current path. Returns false when no waypoint remains. */
	bool FollowNavigationPath(float DeltaTime);

	/** Drop the current path and force a fresh repath on the next chase update. */
	void ClearNavigationPath();

	/** Scan the loaded column around a foot voxel for a standable floor. */
	bool FindNavigationFloor(int32 VoxelX, int32 VoxelY, int32 VoxelZ, int32& OutFloorZ) const;

	/** Attack behavior */
	void ProcessAttack(float DeltaTime, AActor* Target);

	/** Creeper explosion behavior */
	void ProcessExplosion(float DeltaTime, AActor* Target);

	float WanderTimer = 0.0f;
	bool bWanderAvailable = false;
	bool bWanderActive = false;
	FVector WanderDirection = FVector::ZeroVector;
	float SunBurnAccumulator = 0.0f;

	FMobGoalScheduler GoalScheduler;
	FMobMemoryBank MemoryBank;
	float SensorTimer = 0.0f;

	TArray<FIntVector> NavigationPath;
	int32 NavigationWaypointIndex = 0;
	float RepathTimer = 0.0f;
	float StuckTimer = 0.0f;
	FVector LastNavigationTarget = FVector(FLT_MAX, FLT_MAX, FLT_MAX);

	/** Timer handles for tick-replacement (bCanEverTick = false per ADR-0009). */
	FTimerHandle SunlightBurnTimerHandle;
	FTimerHandle MobUpdateTimerHandle;
};
