#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/DamageTypes.h"
#include "Simulation/SimulationCadenceReceiver.h"
#include "PlayerVitalSystem.generated.h"

class UAbilitySystemComponent;
class UCharacterAttributeSet;
class AMobCharacter;
class APawn;
class APlayerController;
class UAudioComponent;
class USoundWaveProcedural;
struct FOnAttributeChangeData;

/** Delegate for health changes */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnHealthChanged, float, NewHealth, float, MaxHealth, float, DamageAmount);

/** Delegate for stamina changes */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnStaminaChanged, float, NewStamina, float, MaxStamina);

/** Delegate for XP changes */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnXPChanged, int32, CurrentXP, int32, XPToNextLevel, int32, Level);

/** Delegate for player death */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPlayerDied);

/** Delegate for a damage event that actually removed health. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnPlayerDamaged, EDamageType, DamageType, float, Amount);

/** Delegate for a melee hit that actually dealt damage. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnPlayerMeleeHit, AActor*, Target, float, Damage, EDamageType, DamageType);

/** Delegate for level up */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLevelUp, int32, NewLevel);

/**
 * UPlayerVitalSystem
 *
 * Owns the player's GAS ability system and exposes the vitals facade used by the HUD, mobs,
 * projectiles, and XP pickups. Health, stamina, armor, attack power, and movement speed live in
 * UCharacterAttributeSet; this component only drives them and mirrors them for Blueprint/UI.
 *
 * It creates its AbilitySystemComponent on the owning Pawn when the Pawn does not already
 * provide one, so the existing Blueprint character needs no reparenting.
 *
 * Health: 20.0 max (10 hearts × 2 half-hearts), natural regen 1 HP per 4 seconds.
 * XP: Level formula XPToNextLevel = 7 + (Level * 3), matching simplified Minecraft curve.
 */
UCLASS(BlueprintType, Blueprintable, ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class LAMPLIGHTER_API UPlayerVitalSystem : public UActorComponent, public ISimulationCadenceReceiver
{
	GENERATED_BODY()

public:
	UPlayerVitalSystem();

	/** Scheduler-owned cadence entry point (Game Thread). */
	virtual void HandleSimulationCadence(ELegacySimulationProbe Probe, double StepSeconds) override;

	// ==================== GAS ====================

	/** Ability system owned by the player Pawn (created at BeginPlay when absent). */
	UFUNCTION(BlueprintPure, Category = "Vitals|GAS")
	UAbilitySystemComponent* GetAbilitySystemComponent() const { return AbilitySystemComponent; }

	/** Shared attribute set carrying health, stamina, armor, attack power, and move speed. */
	UFUNCTION(BlueprintPure, Category = "Vitals|GAS")
	UCharacterAttributeSet* GetCharacterAttributeSet() const { return AttributeSet; }

	// ==================== HEALTH ====================

	/** Starting/maximum health. Applied to the attribute set on BeginPlay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Health")
	float MaxHealth = 20.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|Health")
	float CurrentHealth = 20.0f;

	/** Whether natural health regeneration is enabled */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Health")
	bool bRegenEnabled = true;

	/** Health regeneration rate (HP per second, default: 0.25 = 1 HP every 4s) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Health")
	float RegenRate = 0.25f;

	/** Whether the player is currently alive */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|Health")
	bool bIsAlive = true;

	/** Automatically respawn after the death delay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Death")
	bool bAutoRespawn = true;

	/** Delay before the automatic respawn, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Death", meta = (ClampMin = "0.5", ClampMax = "30.0"))
	float RespawnDelaySeconds = 3.0f;

	// ==================== STAMINA ====================

	/** Starting/maximum stamina. Applied to the attribute set on BeginPlay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Stamina")
	float MaxStamina = 100.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|Stamina")
	float CurrentStamina = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Stamina")
	bool bStaminaRegenEnabled = true;

	/** Stamina restored per second while below maximum. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Stamina")
	float StaminaRegenRate = 10.0f;

	/** Play the authored low-stamina breath loop when the sprint meter is low. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Stamina")
	bool bLowStaminaBreathEnabled = true;

	/** True while the out-of-breath loop is playing (diagnostics/tests). */
	UFUNCTION(BlueprintPure, Category = "Vitals|Stamina")
	bool IsLowStaminaBreathActive() const { return bBreathActive; }

	/** 0..1 sprint meter if the Blueprint character exposes one, otherwise GAS stamina. */
	UFUNCTION(BlueprintPure, Category = "Vitals|Stamina")
	float GetSprintMeterPercent() const;

	/** Bench/debug: force the sprint meter (and GAS stamina) to a fraction of its maximum. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Stamina")
	void DebugSetSprintMeterPercent(float Percent);

	/** Bench/debug: set health to a fraction of max and broadcast the change. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	void DebugSetHealthPercent(float Percent);

	// ==================== COMBAT ====================

	/** Starting armor points (0-20). Combat damage is mitigated through the Minecraft formula. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Combat", meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float Armor = 0.0f;

	/** Starting attack power used by abilities and tool damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Combat", meta = (ClampMin = "0.0"))
	float AttackPower = 1.0f;

	/** Enables the built-in left-click melee attack. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Combat")
	bool bEnableMeleeAttack = true;

	/** Melee reach in Unreal units (300 = 3 blocks). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Combat", meta = (ClampMin = "50.0", ClampMax = "600.0"))
	float MeleeAttackRange = 300.0f;

	/** Damage dealt with no sword equipped. Higher than Minecraft's fist for playability. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Combat", meta = (ClampMin = "1.0", ClampMax = "20.0"))
	float UnarmedAttackDamage = 3.0f;

	/** Minimum time between two melee hits. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vitals|Combat", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float MeleeAttackCooldown = 0.35f;

	/** Resolve the first living mob in the view cone with line of sight. */
	UFUNCTION(BlueprintPure, Category = "Vitals|Combat")
	static AMobCharacter* FindMeleeTarget(
		APlayerController* PlayerController,
		APawn* Instigator,
		float Range = 300.0f);

	/** Trace the player view and damage the first mob in reach. Returns true when a mob was hit. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Combat")
	bool TryMeleeAttack();

	// ==================== EXPERIENCE ====================

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|XP")
	int32 CurrentXP = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|XP")
	int32 XPToNextLevel = 7;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|XP")
	int32 Level = 0;

	/** Normalized XP progress [0.0 - 1.0] for UI progress bar */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|XP")
	float XPProgress = 0.0f;

	// ==================== EVENTS ====================

	UPROPERTY(BlueprintAssignable, Category = "Vitals|Events")
	FOnHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Vitals|Events")
	FOnStaminaChanged OnStaminaChanged;

	UPROPERTY(BlueprintAssignable, Category = "Vitals|Events")
	FOnXPChanged OnXPChanged;

	UPROPERTY(BlueprintAssignable, Category = "Vitals|Events")
	FOnPlayerDied OnPlayerDied;

	UPROPERTY(BlueprintAssignable, Category = "Vitals|Events")
	FOnPlayerDamaged OnPlayerDamaged;

	UPROPERTY(BlueprintAssignable, Category = "Vitals|Events")
	FOnPlayerMeleeHit OnPlayerMeleeHit;

	UPROPERTY(BlueprintAssignable, Category = "Vitals|Events")
	FOnLevelUp OnLevelUp;

	// ==================== HEALTH FUNCTIONS ====================

	/** Apply damage to the player. Returns actual damage dealt after armor. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	float ApplyDamage(float DamageAmount, AActor* DamageSource = nullptr);

	/** Apply a typed damage event. Armor and poison lethality follow the category. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	float ApplyDamageContext(const FDamageContext& Context);

	/** Heal the player by the given amount. Returns actual health restored. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	float Heal(float HealAmount);

	/** Apply or refresh a burning DOT through GAS. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	bool ApplyBurning(float DurationSeconds = 4.0f, float DamagePerTick = 1.0f);

	/** Apply or refresh a poison DOT through GAS. Poison cannot kill. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	bool ApplyPoison(float DurationSeconds = 6.0f, float DamagePerTick = 1.0f);

	/** Remove all active burning and poison effects. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	void ClearDamageOverTime();

	/** Instantly kill the player */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	void Kill();

	/** Respawn the player with full health at the given location */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Health")
	void Respawn(const FVector& SpawnLocation);

	/**
	 * Restore a saved vitals snapshot without firing the death or respawn pipeline.
	 *
	 * Used by world loading. The health is clamped to [1, MaxHealth] so a save written in the
	 * same frame as a death cannot trap the player in an instant-death loop. XP is restored as
	 * authored rather than recomputed from the level curve, because the save is the source of
	 * truth for progression.
	 */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Save")
	void RestoreSaveState(
		float InHealth,
		float InStamina,
		float InArmor,
		int32 InCurrentXP,
		int32 InLevel,
		int32 InXPToNextLevel);

	/** Returns health as a normalized value [0.0 - 1.0] for UI */
	UFUNCTION(BlueprintPure, Category = "Vitals|Health")
	float GetHealthPercent() const { return MaxHealth > 0.0f ? CurrentHealth / MaxHealth : 0.0f; }

	// ==================== STAMINA FUNCTIONS ====================

	/** Consume stamina. Returns false when the player does not have enough. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Stamina")
	bool ConsumeStamina(float Amount);

	/** Restore stamina. Returns the amount actually restored. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Stamina")
	float RestoreStamina(float Amount);

	UFUNCTION(BlueprintPure, Category = "Vitals|Stamina")
	float GetStaminaPercent() const { return MaxStamina > 0.0f ? CurrentStamina / MaxStamina : 0.0f; }

	// ==================== COMBAT FUNCTIONS ====================

	/** Set armor points (0-20) on the GAS attribute set. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Combat")
	void SetArmor(float NewArmor);

	UFUNCTION(BlueprintPure, Category = "Vitals|Combat")
	float GetArmorValue() const;

	/** Set attack power on the GAS attribute set. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|Combat")
	void SetAttackPower(float NewAttackPower);

	UFUNCTION(BlueprintPure, Category = "Vitals|Combat")
	float GetAttackPowerValue() const;

	// ==================== XP FUNCTIONS ====================

	/** Add XP to the player. Handles level-up logic. */
	UFUNCTION(BlueprintCallable, Category = "Vitals|XP")
	void AddXP(int32 Amount);

	/** Returns the XP required to reach the next level */
	UFUNCTION(BlueprintPure, Category = "Vitals|XP")
	static int32 CalculateXPForLevel(int32 InLevel);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** Resolve or create the Pawn's ability system and attribute set. */
	bool ResolveAbilitySystem();

	/** Push the configured starting stats into the attribute set and bind delegates. */
	void InitializeGAS();

	void RegisterGASDelegates();

	void OnHealthAttributeChanged(const FOnAttributeChangeData& Data);
	void OnMaxHealthAttributeChanged(const FOnAttributeChangeData& Data);
	void OnStaminaAttributeChanged(const FOnAttributeChangeData& Data);
	void OnMaxStaminaAttributeChanged(const FOnAttributeChangeData& Data);
	void OnMoveSpeedAttributeChanged(const FOnAttributeChangeData& Data);

	/** Movement speed used to seed the GAS attribute. */
	float ResolveMoveSpeed() const;

	float RegenAccumulator = 0.0f;
	float StaminaRegenAccumulator = 0.0f;

	void ProcessRegen(float DeltaTime);
	void ProcessStaminaRegen(float DeltaTime);

	/** Build the procedural breath loop and attach it to the owner. */
	void EnsureLowStaminaBreathAudio();

	/** Start/stop the loop from the current sprint meter. Called at the vitals cadence. */
	void UpdateLowStaminaBreath();

	UPROPERTY()
	TObjectPtr<UAudioComponent> BreathAudio;

	UPROPERTY()
	TObjectPtr<USoundWaveProcedural> BreathWave;

	bool bBreathActive = false;
	bool bSprintBridgeLogged = false;
	float BreathVolume = 0.0f;

	/** Broadcast OnPlayerDamaged and play the world impact cue for a resolved hit. */
	void PublishDamageTaken(const FDamageContext& Context, float ActualDamage);

	/** Apply the death transition and publish one FDeathEvent. */
	void HandleDeath(const FDamageContext& Context);
	void HandleRespawnTimer();
	void RecalculateXPProgress();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|GAS", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vitals|GAS", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCharacterAttributeSet> AttributeSet;

	bool bGASInitialized = false;
	FTimerHandle RespawnTimerHandle;
	double LastMeleeAttackTime = -1000.0;

	/** Context captured while a GAS damage effect resolves, so death keeps attribution. */
	FDamageContext PendingDamageContext;
};
