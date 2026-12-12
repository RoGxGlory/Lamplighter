#include "Combat/CombatCameraShake.h"

UCombatCameraShake::UCombatCameraShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	OscillationDuration = 0.22f;
	OscillationBlendInTime = 0.02f;
	OscillationBlendOutTime = 0.16f;

	RotOscillation.Pitch.Amplitude = 0.9f;
	RotOscillation.Pitch.Frequency = 22.0f;
	RotOscillation.Yaw.Amplitude = 0.55f;
	RotOscillation.Yaw.Frequency = 18.0f;
	RotOscillation.Roll.Amplitude = 0.35f;
	RotOscillation.Roll.Frequency = 16.0f;

	LocOscillation.Z.Amplitude = 1.1f;
	LocOscillation.Z.Frequency = 20.0f;
}
