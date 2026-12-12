// LAMPLIGHTER - typed damage context shared by the player and mobs.

#pragma once

#include "CoreMinimal.h"
#include "DamageTypes.generated.h"

class AActor;

/** Damage category. Armor and lethality rules are keyed on this, never on a string. */
UENUM(BlueprintType)
enum class EDamageType : uint8
{
	Generic    = 0 UMETA(DisplayName = "Generic"),
	Melee      = 1 UMETA(DisplayName = "Melee"),
	Projectile = 2 UMETA(DisplayName = "Projectile"),
	Explosion  = 3 UMETA(DisplayName = "Explosion"),
	Fire       = 4 UMETA(DisplayName = "Fire"),
	Fall       = 5 UMETA(DisplayName = "Fall"),
	Poison     = 6 UMETA(DisplayName = "Poison"),
	Contact    = 7 UMETA(DisplayName = "Contact"),
	Magic      = 8 UMETA(DisplayName = "Magic"),
	Drowning   = 9 UMETA(DisplayName = "Drowning")
};

/**
 * One damage event.
 *
 * Plain data with weak actor references, so it can be passed through Blueprint, logs, tests and
 * a future worker-side combat snapshot without owning an actor.
 */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FDamageContext
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	float Amount = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	EDamageType Type = EDamageType::Generic;

	/** Actor that caused the damage (mob, projectile owner, hazard). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	TObjectPtr<AActor> Instigator = nullptr;

	/** Direct source actor when it differs from the instigator (arrow, explosion, beam). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	TObjectPtr<AActor> Source = nullptr;

	/** Skip the armor formula for this event (environmental, contact kill, test). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	bool bIgnoreArmor = false;

	/** Poison and other non-lethal types set this false; the target floors at 1 HP. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	bool bCanKill = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	FVector HitLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	FVector HitNormal = FVector::ZeroVector;

	/** Optional gameplay tag name for cues/loot context. Never used for rules. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
	FName DamageTag;

	FDamageContext() = default;

	FDamageContext(float InAmount, EDamageType InType, AActor* InInstigator = nullptr);
};

namespace LamplighterCombat
{
	/** True when the armor formula applies to this category. */
	LAMPLIGHTER_API bool UsesArmor(EDamageType Type);

	/** False for poison and other sources that must leave the target at 1 HP. */
	LAMPLIGHTER_API bool CanKill(EDamageType Type);

	/** Stable tag name for logs and cue selection, e.g. "Damage.Melee". */
	LAMPLIGHTER_API FName GetDamageTag(EDamageType Type);
}
