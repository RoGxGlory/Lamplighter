#include "Misc/AutomationTest.h"
#include "UI/GameSettingsSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSettingsPresetScaleMappingTest,
	"Lamplighter.Settings.PresetScaleMapping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSettingsPresetScaleMappingTest::RunTest(const FString& Parameters)
{
	TestEqual(
		TEXT("Quality maps to native 100%"),
		UGameSettingsSubsystem::ResolutionScaleForPreset(ELamplighterGraphicsPreset::Quality),
		100);

	TestEqual(
		TEXT("Performance maps to TSR 67%"),
		UGameSettingsSubsystem::ResolutionScaleForPreset(ELamplighterGraphicsPreset::Performance),
		67);

	TestEqual(
		TEXT("Custom keeps 100% by default"),
		UGameSettingsSubsystem::ResolutionScaleForPreset(ELamplighterGraphicsPreset::Custom),
		100);

	TestEqual(
		TEXT("100% resolves to Quality"),
		static_cast<int32>(UGameSettingsSubsystem::PresetForResolutionScale(100)),
		static_cast<int32>(ELamplighterGraphicsPreset::Quality));

	TestEqual(
		TEXT("67% resolves to Performance"),
		static_cast<int32>(UGameSettingsSubsystem::PresetForResolutionScale(67)),
		static_cast<int32>(ELamplighterGraphicsPreset::Performance));

	TestEqual(
		TEXT("80% resolves to Custom"),
		static_cast<int32>(UGameSettingsSubsystem::PresetForResolutionScale(80)),
		static_cast<int32>(ELamplighterGraphicsPreset::Custom));

	TestEqual(
		TEXT("50% resolves to Custom"),
		static_cast<int32>(UGameSettingsSubsystem::PresetForResolutionScale(50)),
		static_cast<int32>(ELamplighterGraphicsPreset::Custom));

	return true;
}

#endif
