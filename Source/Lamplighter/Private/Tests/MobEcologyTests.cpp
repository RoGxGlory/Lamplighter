#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "MobSpawnerSystem.h"
#include "MobTypes.h"
#include "UI/CombatOverlayRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMobEcologyRulesTest,
	"Lamplighter.Mob.EcologyRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMobEcologyRulesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("rock elemental is day-neutral"),
		LamplighterMobRules::IsDayNeutral(EMobType::RockElemental));
	TestTrue(TEXT("spider is day-neutral"),
		LamplighterMobRules::IsDayNeutral(EMobType::Spider));
	TestFalse(TEXT("eye elemental is not day-neutral"),
		LamplighterMobRules::IsDayNeutral(EMobType::EyeElemental));

	TestFalse(TEXT("rock elemental is passive during the day"),
		LamplighterMobRules::IsAggressive(EMobType::RockElemental, false));
	TestTrue(TEXT("a provoked rock retaliates during the day"),
		LamplighterMobRules::IsAggressiveOrProvoked(EMobType::RockElemental, false, true));
	TestTrue(TEXT("rock elemental is aggressive at night"),
		LamplighterMobRules::IsAggressive(EMobType::RockElemental, true));
	TestFalse(TEXT("spider is passive during the day"),
		LamplighterMobRules::IsAggressive(EMobType::Spider, false));
	TestTrue(TEXT("spider is aggressive at night"),
		LamplighterMobRules::IsAggressive(EMobType::Spider, true));
	TestTrue(TEXT("creeper keeps its normal aggression"),
		LamplighterMobRules::IsAggressive(EMobType::Creeper, false));

	TestFalse(TEXT("eye elementals are not allowed to spawn during the day"),
		LamplighterMobRules::IsSpawnAllowed(EMobType::EyeElemental, false));
	TestTrue(TEXT("eye elementals are allowed to spawn at night"),
		LamplighterMobRules::IsSpawnAllowed(EMobType::EyeElemental, true));
	TestTrue(TEXT("rock elementals spawn during the day"),
		LamplighterMobRules::IsSpawnAllowed(EMobType::RockElemental, false));
	TestTrue(TEXT("spiders spawn during the day"),
		LamplighterMobRules::IsSpawnAllowed(EMobType::Spider, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMobEcologyStatsTest,
	"Lamplighter.Mob.EcologyStats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMobEcologyStatsTest::RunTest(const FString& Parameters)
{
	const FMobDefinition Rock = FMobDefinition::GetDefaultDefinition(EMobType::RockElemental);
	const FMobDefinition Eye = FMobDefinition::GetDefaultDefinition(EMobType::EyeElemental);
	const FMobDefinition Spider = FMobDefinition::GetDefaultDefinition(EMobType::Spider);
	const FMobDefinition Creeper = FMobDefinition::GetDefaultDefinition(EMobType::Creeper);

	TestEqual(TEXT("rock health"), Rock.MaxHealth, 40.0f);
	TestEqual(TEXT("rock speed"), Rock.MoveSpeed, 110.0f);
	TestEqual(TEXT("rock damage"), Rock.AttackDamage, 5.0f);
	TestEqual(TEXT("eye health"), Eye.MaxHealth, 30.0f);
	TestEqual(TEXT("eye speed"), Eye.MoveSpeed, 140.0f);
	TestEqual(TEXT("eye damage is halved"), Eye.AttackDamage, 1.5f);
	TestEqual(TEXT("eye damage is half of the old 3.0"), Eye.AttackDamage * 2.0f, 3.0f);
	TestEqual(TEXT("spider health"), Spider.MaxHealth, 16.0f);
	TestEqual(TEXT("spider speed"), Spider.MoveSpeed, 300.0f);
	TestEqual(TEXT("creeper health"), Creeper.MaxHealth, 20.0f);
	TestEqual(TEXT("creeper speed"), Creeper.MoveSpeed, 250.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMobEcologySpawnWeightsTest,
	"Lamplighter.Mob.SpawnWeights",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMobEcologySpawnWeightsTest::RunTest(const FString& Parameters)
{
	const TArray<FMobSpawnWeight> Weights = {
		{EMobType::RockElemental, 40.0f},
		{EMobType::EyeElemental, 25.0f},
		{EMobType::Spider, 20.0f},
		{EMobType::Creeper, 15.0f}
	};

	const TArray<FMobSpawnWeight> Day = UMobSpawnerSystem::BuildAllowedTypeWeights(Weights, false);
	const TArray<FMobSpawnWeight> Night = UMobSpawnerSystem::BuildAllowedTypeWeights(Weights, true);

	TestEqual(TEXT("day removes the night-only eye"), Day.Num(), 3);
	TestEqual(TEXT("night keeps all four types"), Night.Num(), 4);

	float DayTotal = 0.0f;
	for (const FMobSpawnWeight& Entry : Day)
	{
		DayTotal += Entry.Weight;
		TestTrue(TEXT("day table never contains the eye"),
			Entry.MobType != EMobType::EyeElemental);
	}
	TestEqual(TEXT("day weight total excludes the eye"), DayTotal, 75.0f, 0.001f);

	bool bNightHasEye = false;
	for (const FMobSpawnWeight& Entry : Night)
	{
		bNightHasEye |= Entry.MobType == EMobType::EyeElemental;
	}
	TestTrue(TEXT("night table contains the eye"), bNightHasEye);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FHudBloodOverlayTest,
	"Lamplighter.UI.BloodOverlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHudBloodOverlayTest::RunTest(const FString& Parameters)
{
	using LamplighterUI::ComputeBloodOverlayOpacity;
	TestEqual(TEXT("full health is clean"), ComputeBloodOverlayOpacity(1.0f, false), 0.0f);
	TestEqual(TEXT("70 percent is clean"), ComputeBloodOverlayOpacity(0.70f, false), 0.0f);
	TestTrue(TEXT("35 percent shows blood"), ComputeBloodOverlayOpacity(0.35f, false) > 0.3f);
	TestTrue(TEXT("10 percent is heavier than 35 percent"),
		ComputeBloodOverlayOpacity(0.10f, false) > ComputeBloodOverlayOpacity(0.35f, false));
	TestTrue(TEXT("death keeps a heavy wash"), ComputeBloodOverlayOpacity(0.0f, true) > 0.8f);
	TestTrue(TEXT("the overlay never exceeds 1"), ComputeBloodOverlayOpacity(0.0f, false) <= 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FLowStaminaBreathTest,
	"Lamplighter.Vitals.LowStaminaBreath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLowStaminaBreathTest::RunTest(const FString& Parameters)
{
	using LamplighterUI::ComputeLowStaminaBreathVolume;
	TestEqual(TEXT("rested player is silent"), ComputeLowStaminaBreathVolume(0.50f), 0.0f);
	TestEqual(TEXT("25 percent is silent"), ComputeLowStaminaBreathVolume(0.25f), 0.0f);
	TestTrue(TEXT("10 percent is audible"), ComputeLowStaminaBreathVolume(0.10f) > 0.2f);
	TestTrue(TEXT("empty stamina is the loudest"),
		ComputeLowStaminaBreathVolume(0.0f) > ComputeLowStaminaBreathVolume(0.10f));
	TestTrue(TEXT("volume stays bounded"),
		ComputeLowStaminaBreathVolume(0.0f) <= 0.55f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
