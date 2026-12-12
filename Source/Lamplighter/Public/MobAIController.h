#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "MobAIController.generated.h"

class AMobCharacter;
class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;

/**
 * AMobAIController
 *
 * AIController for hostile mobs. Owns the UAIPerceptionComponent (sight + hearing)
 * and exposes the perceived target to the mob's native goal scheduler. The previously
 * created UStateTreeAIComponent had no StateTree asset, so it only produced runtime
 * errors and a disabled tick; it is intentionally absent until a configured tree exists.
 * ADR-0009 remains the target architecture, but the native scheduler is authoritative
 * today and must stay functional without a StateTree.
 */
UCLASS(BlueprintType, Blueprintable)
class LAMPLIGHTER_API AMobAIController : public AAIController
{
	GENERATED_BODY()

public:
	AMobAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	/** Returns the controlled mob pawn. */
	UFUNCTION(BlueprintPure, Category = "Mob|AI")
	AMobCharacter* GetMob() const;

	/** Last actor successfully perceived (player). */
	UFUNCTION(BlueprintPure, Category = "Mob|AI")
	AActor* GetPerceivedTarget() const { return CurrentTarget.Get(); }

	/** Override the perceived target (used by StateTree tasks / Blueprint). */
	UFUNCTION(BlueprintCallable, Category = "Mob|AI")
	void SetPerceivedTarget(AActor* NewTarget);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AI|Perception")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AI|Perception")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	UPROPERTY()
	TWeakObjectPtr<AActor> CurrentTarget;

	UFUNCTION()
	void OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void ConfigurePerceptionForMob(AMobCharacter* Mob);
};