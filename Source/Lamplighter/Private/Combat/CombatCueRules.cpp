#include "Combat/CombatCueRules.h"

FCombatCueSpec LamplighterCombat::MakeCueSpec(const EDamageType Type, const bool bLethal)
{
	FCombatCueSpec Spec;

	switch (Type)
	{
	case EDamageType::Melee:
		Spec.Color = FLinearColor(0.95f, 0.42f, 0.18f);
		Spec.ShakeScale = 0.65f;
		Spec.LightRadius = 230.0f;
		Spec.LightIntensity = 7000.0f;
		Spec.SoundPitch = 0.95f;
		break;

	case EDamageType::Projectile:
		Spec.Color = FLinearColor(1.0f, 0.82f, 0.38f);
		Spec.ShakeScale = 0.5f;
		Spec.LightRadius = 190.0f;
		Spec.LightIntensity = 5500.0f;
		Spec.SoundPitch = 1.15f;
		break;

	case EDamageType::Explosion:
		Spec.Color = FLinearColor(1.0f, 0.55f, 0.12f);
		Spec.ShakeScale = 1.2f;
		Spec.LightRadius = 430.0f;
		Spec.LightIntensity = 16000.0f;
		Spec.ImpactScale = 1.8f;
		Spec.SoundVolume = 0.9f;
		Spec.SoundPitch = 0.7f;
		break;

	case EDamageType::Fire:
		Spec.Color = FLinearColor(1.0f, 0.35f, 0.05f);
		Spec.ShakeScale = 0.45f;
		Spec.LightRadius = 270.0f;
		Spec.LightIntensity = 9000.0f;
		Spec.SoundPitch = 1.25f;
		break;

	case EDamageType::Fall:
		Spec.Color = FLinearColor(0.78f, 0.76f, 0.7f);
		Spec.ShakeScale = 0.85f;
		Spec.LightRadius = 140.0f;
		Spec.LightIntensity = 3500.0f;
		Spec.SoundVolume = 0.8f;
		Spec.SoundPitch = 0.62f;
		break;

	case EDamageType::Poison:
		Spec.Color = FLinearColor(0.28f, 0.85f, 0.22f);
		Spec.ShakeScale = 0.25f;
		Spec.LightRadius = 200.0f;
		Spec.LightIntensity = 4500.0f;
		Spec.SoundPitch = 1.45f;
		break;

	case EDamageType::Contact:
		Spec.Color = FLinearColor(0.72f, 0.88f, 1.0f);
		Spec.ShakeScale = 0.9f;
		Spec.LightRadius = 210.0f;
		Spec.LightIntensity = 6500.0f;
		Spec.SoundVolume = 0.8f;
		Spec.SoundPitch = 0.85f;
		break;

	case EDamageType::Magic:
		Spec.Color = FLinearColor(0.55f, 0.28f, 1.0f);
		Spec.ShakeScale = 0.55f;
		Spec.LightRadius = 260.0f;
		Spec.LightIntensity = 8000.0f;
		Spec.SoundPitch = 1.3f;
		break;

	case EDamageType::Drowning:
		Spec.Color = FLinearColor(0.12f, 0.45f, 0.95f);
		Spec.ShakeScale = 0.3f;
		Spec.LightRadius = 180.0f;
		Spec.LightIntensity = 3800.0f;
		Spec.SoundVolume = 0.45f;
		Spec.SoundPitch = 0.78f;
		break;

	case EDamageType::Generic:
	default:
		Spec.Color = FLinearColor(0.85f, 0.32f, 0.16f);
		Spec.ShakeScale = 0.5f;
		Spec.LightRadius = 220.0f;
		Spec.LightIntensity = 6000.0f;
		break;
	}

	if (bLethal)
	{
		Spec.ShakeScale *= 1.4f;
		Spec.LightRadius *= 1.3f;
		Spec.LightIntensity *= 1.5f;
		Spec.ImpactScale *= 1.35f;
		Spec.SoundVolume = FMath::Min(1.0f, Spec.SoundVolume * 1.2f);
		Spec.SoundPitch *= 0.9f;
	}

	return Spec;
}
