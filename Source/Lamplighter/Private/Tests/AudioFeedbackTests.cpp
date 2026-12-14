#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Audio/ProceduralSfx.h"
#include "UI/LamplighterUIStyle.h"
#include "VoxelDataTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAudioProceduralRulesTest,
	"Lamplighter.Audio.ProceduralRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAudioProceduralRulesTest::RunTest(const FString& Parameters)
{
	for (const ELamplighterSfx Cue : {
		ELamplighterSfx::BlockBreakStone,
		ELamplighterSfx::BlockBreakWood,
		ELamplighterSfx::BlockBreakSoft,
		ELamplighterSfx::BlockBreakGlass,
		ELamplighterSfx::BlockPlaceStone,
		ELamplighterSfx::FootstepStone,
		ELamplighterSfx::Pickup,
		ELamplighterSfx::MobGroan,
		ELamplighterSfx::AngelGrind,
		ELamplighterSfx::AmbienceNight })
	{
		const FLamplighterSfxSpec Spec = LamplighterAudio::GetSfxSpec(Cue, 3);
		TestTrue(TEXT("cue duration is positive"), Spec.Duration > 0.0f);
		TestTrue(TEXT("cue frequency is positive"), Spec.StartFrequency > 0.0f);
		TestTrue(TEXT("cue volume is audible"), Spec.Volume > 0.0f && Spec.Volume <= 1.0f);
	}

	const FLamplighterSfxSpec A = LamplighterAudio::GetSfxSpec(ELamplighterSfx::FootstepStone, 0);
	const FLamplighterSfxSpec B = LamplighterAudio::GetSfxSpec(ELamplighterSfx::FootstepStone, 7);
	TestTrue(TEXT("variants change footstep pitch"), !FMath::IsNearlyEqual(A.StartFrequency, B.StartFrequency));

	TestTrue(TEXT("stone breaks as stone"),
		LamplighterAudio::BreakCueForBlock(static_cast<uint8>(EBlockType::Stone))
			== ELamplighterSfx::BlockBreakStone);
	TestTrue(TEXT("wood breaks as wood"),
		LamplighterAudio::BreakCueForBlock(static_cast<uint8>(EBlockType::Wood_Planks))
			== ELamplighterSfx::BlockBreakWood);
	TestTrue(TEXT("dirt breaks as soft"),
		LamplighterAudio::BreakCueForBlock(static_cast<uint8>(EBlockType::Dirt))
			== ELamplighterSfx::BlockBreakSoft);
	TestTrue(TEXT("glass breaks as glass"),
		LamplighterAudio::BreakCueForBlock(static_cast<uint8>(EBlockType::Glass))
			== ELamplighterSfx::BlockBreakGlass);

	TestTrue(TEXT("walking footsteps are slower than sprinting"),
		LamplighterAudio::GetFootstepInterval(250.0f) > LamplighterAudio::GetFootstepInterval(500.0f));
	TestTrue(TEXT("footstep interval is bounded"),
		LamplighterAudio::GetFootstepInterval(10000.0f) >= 0.26f
		&& LamplighterAudio::GetFootstepInterval(0.0f) <= 0.55f);

	TestTrue(TEXT("underground bed wins at any hour"),
		LamplighterAudio::AmbienceFor(0.25f, true, 0) == ELamplighterSfx::AmbienceUnderground);
	TestTrue(TEXT("night bed after dark"),
		LamplighterAudio::AmbienceFor(0.8f, false, 0) == ELamplighterSfx::AmbienceNight);
	TestTrue(TEXT("day bed at noon"),
		LamplighterAudio::AmbienceFor(0.25f, false, 0) == ELamplighterSfx::AmbienceDay);

	const float Pitch = LamplighterAudio::GetVariantPitch(5, 0.06f);
	TestTrue(TEXT("variant pitch stays within 6 percent"),
		Pitch >= 0.94f && Pitch <= 1.06f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCriticalIndicatorColourTest,
	"Lamplighter.UI.CriticalIndicatorColour",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCriticalIndicatorColourTest::RunTest(const FString& Parameters)
{
	const FLinearColor Danger(0.95f, 0.20f, 0.12f, 0.8f);
	TestTrue(TEXT("off keeps the colour unchanged"),
		LamplighterUI::CriticalIndicatorColor(Danger, 0).Equals(Danger, 0.001f));

	const FLinearColor Deut = LamplighterUI::CriticalIndicatorColor(Danger, 1);
	const FLinearColor Prot = LamplighterUI::CriticalIndicatorColor(Danger, 2);
	const FLinearColor Trit = LamplighterUI::CriticalIndicatorColor(Danger, 3);
	TestFalse(TEXT("deuteranopia changes danger"),
		Deut.Equals(Danger, 0.001f));
	TestFalse(TEXT("deuteranopia and protanopia differ"),
		Deut.Equals(Prot, 0.001f));
	TestTrue(TEXT("alpha is preserved"), FMath::IsNearlyEqual(Deut.A, Danger.A, 0.001f));
	TestTrue(TEXT("tritanopia changes danger"),
		!Trit.Equals(Danger, 0.001f));

	const FLinearColor SafeGreen(0.20f, 0.80f, 0.30f, 1.0f);
	const FLinearColor GreenMapped = LamplighterUI::CriticalIndicatorColor(SafeGreen, 1);
	TestFalse(TEXT("green-dominant cues are remapped"),
		GreenMapped.Equals(SafeGreen, 0.001f));

	return true;
}

#endif
