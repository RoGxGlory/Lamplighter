// LAMPLIGHTER - unified death event pipeline.

#pragma once

#include "CoreMinimal.h"
#include "Combat/DamageTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "DeathPipelineSubsystem.generated.h"

class AActor;

/** One authoritative death observation, shared by the player and every mob. */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FDeathEvent
{
	GENERATED_BODY()

	/** Actor that died. */
	UPROPERTY(BlueprintReadOnly, Category = "Death")
	TObjectPtr<AActor> Victim = nullptr;

	/** Actor credited with the kill, when known. */
	UPROPERTY(BlueprintReadOnly, Category = "Death")
	TObjectPtr<AActor> Killer = nullptr;

	/** Damage category that produced the lethal hit. */
	UPROPERTY(BlueprintReadOnly, Category = "Death")
	EDamageType DamageType = EDamageType::Generic;

	/** True when the victim is the player pawn. */
	UPROPERTY(BlueprintReadOnly, Category = "Death")
	bool bWasPlayer = false;

	UPROPERTY(BlueprintReadOnly, Category = "Death")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Death")
	double WorldTime = 0.0;

	FDeathEvent() = default;

	FDeathEvent(
		AActor* InVictim,
		AActor* InKiller,
		const EDamageType InDamageType,
		const bool bInWasPlayer,
		const FVector& InLocation,
		const double InWorldTime)
		: Victim(InVictim)
		, Killer(InKiller)
		, DamageType(InDamageType)
		, bWasPlayer(bInWasPlayer)
		, Location(InLocation)
		, WorldTime(InWorldTime)
	{
	}
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDeathEvent, const FDeathEvent&, Event);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnDeathEventNative, const FDeathEvent&);

/**
 * Single observable death pipeline for the world.
 *
 * The player vital system and AMobCharacter report here exactly once per death, after their
 * own state transition. Loot and XP remain in AMobCharacter::HandleDeath, so natural
 * despawns (which never call HandleDeath) cannot produce rewards. The subsystem only records
 * and broadcasts; it owns no actor state.
 */
UCLASS()
class LAMPLIGHTER_API UDeathPipelineSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Record and broadcast a death. Null victims are ignored. */
	UFUNCTION(BlueprintCallable, Category = "Combat|Death")
	void ReportDeath(const FDeathEvent& Event);

	/** Number of deaths reported in this world (diagnostics and tests). */
	UFUNCTION(BlueprintPure, Category = "Combat|Death")
	int32 GetDeathCount() const { return DeathCount; }

	/** Blueprint/UI observation point. */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Death")
	FOnDeathEvent OnDeathEvent;

	/** Native observation point for C++ systems and automation tests. */
	FOnDeathEventNative OnDeathEventNative;

private:
	int32 DeathCount = 0;
};
