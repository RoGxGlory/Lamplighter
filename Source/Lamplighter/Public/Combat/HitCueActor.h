// LAMPLIGHTER - short-lived world-space impact flash.

#pragma once

#include "CoreMinimal.h"
#include "Combat/CombatCueRules.h"
#include "GameFramework/Actor.h"
#include "HitCueActor.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Tiny light-and-core burst spawned at a damage location.
 *
 * It exists to make hits readable in the world without requiring a Niagara asset. The actor is
 * presentation-only, has no collision, casts no shadow, and destroys itself after a fraction of
 * a second.
 */
UCLASS()
class LAMPLIGHTER_API AHitCueActor : public AActor
{
	GENERATED_BODY()

public:
	AHitCueActor();

	/** Apply the cue colour/intensity and start the short lifetime. */
	void InitializeCue(const FCombatCueSpec& Spec);

private:
	UPROPERTY(VisibleAnywhere, Category = "Cue")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Cue")
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(VisibleAnywhere, Category = "Cue")
	TObjectPtr<UStaticMeshComponent> Core;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CoreMaterial;
};
