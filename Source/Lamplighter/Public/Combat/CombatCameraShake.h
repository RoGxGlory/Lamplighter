// LAMPLIGHTER - native camera shake used by combat cues.

#pragma once

#include "CoreMinimal.h"
#include "Shakes/LegacyCameraShake.h"
#include "CombatCameraShake.generated.h"

/** Short, readable hit shake. Scale is supplied by FCombatCueSpec and the user setting. */
UCLASS()
class LAMPLIGHTER_API UCombatCameraShake : public ULegacyCameraShake
{
	GENERATED_BODY()

public:
	UCombatCameraShake(const FObjectInitializer& ObjectInitializer);
};
