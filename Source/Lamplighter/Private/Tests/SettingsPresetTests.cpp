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

	TestEqual(
		TEXT("FSR 100% is Native AA"),
		UGameSettingsSubsystem::FSRQualityModeForScale(100),
		0);

	TestEqual(
		TEXT("FSR 67% is Quality"),
		UGameSettingsSubsystem::FSRQualityModeForScale(67),
		1);

	TestEqual(
		TEXT("FSR 59% is Balanced"),
		UGameSettingsSubsystem::FSRQualityModeForScale(59),
		2);

	TestEqual(
		TEXT("FSR 50% is Performance"),
		UGameSettingsSubsystem::FSRQualityModeForScale(50),
		3);

	TestEqual(
		TEXT("FSR 33% is Ultra Performance"),
		UGameSettingsSubsystem::FSRQualityModeForScale(33),
		4);

	TestEqual(
		TEXT("1440p defaults to Performance"),
		static_cast<int32>(UGameSettingsSubsystem::DefaultPresetForHeight(1440)),
		static_cast<int32>(ELamplighterGraphicsPreset::Performance));

	TestEqual(
		TEXT("1080p defaults to Quality"),
		static_cast<int32>(UGameSettingsSubsystem::DefaultPresetForHeight(1080)),
		static_cast<int32>(ELamplighterGraphicsPreset::Quality));

	TestEqual(
		TEXT("900p defaults to Quality"),
		static_cast<int32>(UGameSettingsSubsystem::DefaultPresetForHeight(900)),
		static_cast<int32>(ELamplighterGraphicsPreset::Quality));

	TestTrue(
		TEXT("TAA is always available"),
		UGameSettingsSubsystem::IsUpscalerAvailable(3));

	return true;
}

#endif
