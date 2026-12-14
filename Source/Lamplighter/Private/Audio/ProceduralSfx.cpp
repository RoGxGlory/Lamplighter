#include "Audio/ProceduralSfx.h"

#include "VoxelDataTypes.h"

namespace
{
	bool IsWoodBlock(const uint8 BlockID)
	{
		switch (static_cast<EBlockType>(BlockID))
		{
		case EBlockType::Wood_Log:
		case EBlockType::Wood_Planks:
		case EBlockType::Crafting_Table:
		case EBlockType::Leaves:
		case EBlockType::Barrel:
		case EBlockType::Fence:
		case EBlockType::Fence_Door:
		case EBlockType::Door:
			return true;
		default:
			return false;
		}
	}

	bool IsSoftBlock(const uint8 BlockID)
	{
		switch (static_cast<EBlockType>(BlockID))
		{
		case EBlockType::Dirt:
		case EBlockType::Grass:
		case EBlockType::Sand:
		case EBlockType::Leaves:
		case EBlockType::Water:
			return true;
		default:
			return false;
		}
	}
}

FLamplighterSfxSpec LamplighterAudio::GetSfxSpec(const ELamplighterSfx Sfx, const int32 Variant)
{
	FLamplighterSfxSpec Spec;
	switch (Sfx)
	{
	case ELamplighterSfx::BlockBreakStone:
		Spec = { 0.22f, 250.0f, 70.0f, 0.34f, 0.65f, 0.05f };
		break;
	case ELamplighterSfx::BlockBreakWood:
		Spec = { 0.18f, 340.0f, 120.0f, 0.24f, 0.55f, 0.06f };
		break;
	case ELamplighterSfx::BlockBreakSoft:
		Spec = { 0.16f, 180.0f, 85.0f, 0.50f, 0.42f, 0.08f };
		break;
	case ELamplighterSfx::BlockBreakGlass:
		Spec = { 0.22f, 920.0f, 380.0f, 0.32f, 0.50f, 0.05f };
		Spec.SecondFrequency = 1460.0f;
		break;
	case ELamplighterSfx::BlockPlaceStone:
		Spec = { 0.12f, 150.0f, 60.0f, 0.14f, 0.52f, 0.04f };
		break;
	case ELamplighterSfx::BlockPlaceWood:
		Spec = { 0.12f, 230.0f, 95.0f, 0.18f, 0.46f, 0.05f };
		break;
	case ELamplighterSfx::BlockPlaceSoft:
		Spec = { 0.12f, 125.0f, 70.0f, 0.30f, 0.38f, 0.06f };
		break;
	case ELamplighterSfx::FootstepStone:
		Spec = { 0.09f, 185.0f, 90.0f, 0.44f, 0.21f, 0.12f };
		break;
	case ELamplighterSfx::FootstepWood:
		Spec = { 0.08f, 265.0f, 140.0f, 0.30f, 0.19f, 0.10f };
		break;
	case ELamplighterSfx::FootstepSoft:
		Spec = { 0.08f, 120.0f, 70.0f, 0.40f, 0.15f, 0.12f };
		break;
	case ELamplighterSfx::Pickup:
		Spec = { 0.14f, 660.0f, 990.0f, 0.02f, 0.42f, 0.03f };
		Spec.SecondFrequency = 1320.0f;
		break;
	case ELamplighterSfx::MobGroan:
		Spec = { 0.55f, 95.0f, 55.0f, 0.20f, 0.48f, 0.05f };
		Spec.TremoloDepth = 0.25f;
		Spec.TremoloRate = 3.2f;
		break;
	case ELamplighterSfx::MobAttack:
		Spec = { 0.22f, 160.0f, 60.0f, 0.40f, 0.62f, 0.05f };
		break;
	case ELamplighterSfx::MobDeath:
		Spec = { 0.80f, 140.0f, 35.0f, 0.25f, 0.62f, 0.04f };
		Spec.TremoloDepth = 0.15f;
		Spec.TremoloRate = 4.0f;
		break;
	case ELamplighterSfx::AngelGrind:
		Spec = { 1.20f, 70.0f, 40.0f, 0.60f, 0.45f, 0.03f };
		Spec.TremoloDepth = 0.35f;
		Spec.TremoloRate = 1.7f;
		break;
	case ELamplighterSfx::PlayerHurt:
		Spec = { 0.25f, 180.0f, 80.0f, 0.35f, 0.62f, 0.04f };
		break;
	case ELamplighterSfx::UiClick:
		Spec = { 0.05f, 900.0f, 700.0f, 0.05f, 0.24f, 0.02f };
		break;
	case ELamplighterSfx::AmbienceDay:
		Spec = { 5.0f, 180.0f, 140.0f, 0.60f, 0.09f, 0.0f };
		Spec.TremoloDepth = 0.40f;
		Spec.TremoloRate = 0.15f;
		break;
	case ELamplighterSfx::AmbienceNight:
		Spec = { 6.0f, 60.0f, 45.0f, 0.50f, 0.12f, 0.0f };
		Spec.TremoloDepth = 0.50f;
		Spec.TremoloRate = 0.08f;
		break;
	case ELamplighterSfx::AmbienceUnderground:
		Spec = { 5.5f, 40.0f, 30.0f, 0.40f, 0.10f, 0.0f };
		Spec.TremoloDepth = 0.60f;
		Spec.TremoloRate = 0.12f;
		break;
	default:
		break;
	}

	// Deterministic pitch/gain micro-variation so repeated footsteps and hits do not machine-gun.
	const float Variation = GetVariantPitch(Variant, Spec.PitchVariation);
	Spec.StartFrequency *= Variation;
	Spec.EndFrequency *= Variation;
	Spec.Volume *= FMath::Clamp(1.0f + Variation * 0.5f, 0.85f, 1.15f);
	return Spec;
}

ELamplighterSfx LamplighterAudio::BreakCueForBlock(const uint8 BlockID, const int32 Variant)
{
	if (BlockID == static_cast<uint8>(EBlockType::Glass))
	{
		return ELamplighterSfx::BlockBreakGlass;
	}
	if (IsWoodBlock(BlockID))
	{
		return ELamplighterSfx::BlockBreakWood;
	}
	if (IsSoftBlock(BlockID))
	{
		return ELamplighterSfx::BlockBreakSoft;
	}
	return ELamplighterSfx::BlockBreakStone;
}

ELamplighterSfx LamplighterAudio::PlaceCueForBlock(const uint8 BlockID)
{
	if (IsWoodBlock(BlockID))
	{
		return ELamplighterSfx::BlockPlaceWood;
	}
	if (IsSoftBlock(BlockID))
	{
		return ELamplighterSfx::BlockPlaceSoft;
	}
	return ELamplighterSfx::BlockPlaceStone;
}

ELamplighterSfx LamplighterAudio::FootstepCueForBlock(const uint8 BlockID)
{
	if (IsWoodBlock(BlockID))
	{
		return ELamplighterSfx::FootstepWood;
	}
	if (IsSoftBlock(BlockID))
	{
		return ELamplighterSfx::FootstepSoft;
	}
	return ELamplighterSfx::FootstepStone;
}

float LamplighterAudio::GetFootstepInterval(const float Speed)
{
	// Walk 250 -> 0.44 s, sprint 500 -> 0.33 s; never faster than a 3 Hz step.
	return FMath::Clamp(0.55f - Speed / 2500.0f, 0.26f, 0.55f);
}

ELamplighterSfx LamplighterAudio::AmbienceFor(
	const float NormalizedTimeOfDay,
	const bool bUnderground,
	const int32 Variant)
{
	if (bUnderground)
	{
		return ELamplighterSfx::AmbienceUnderground;
	}

	const float Time = FMath::Frac(NormalizedTimeOfDay);
	return (Time < 0.25f || Time > 0.75f)
		? ELamplighterSfx::AmbienceNight
		: ELamplighterSfx::AmbienceDay;
}

float LamplighterAudio::GetVariantPitch(const int32 Variant, const float Variation)
{
	if (Variation <= 0.0f)
	{
		return 1.0f;
	}

	const float Noise = FMath::Frac(FMath::Sin(static_cast<float>(Variant) * 12.9898f) * 43758.5453f);
	return 1.0f + (Noise * 2.0f - 1.0f) * Variation;
}
