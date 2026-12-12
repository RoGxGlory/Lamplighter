#include "Misc/AutomationTest.h"

#include "Components/StateTreeAIComponent.h"
#include "EyeElementalCharacter.h"
#include "MobAIController.h"
#include "MobTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FElementalDefinitionTest,
	"Lamplighter.Mobs.ElementalDefinitions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FElementalDefinitionTest::RunTest(const FString& Parameters)
{
	const FMobDefinition Rock = FMobDefinition::GetDefaultDefinition(EMobType::RockElemental);
	TestTrue(TEXT("rock elemental auto-detects as a rock elemental"), Rock.MobType == EMobType::RockElemental);
	TestEqual(TEXT("rock elemental health"), Rock.MaxHealth, 40.0f, 0.001f);
	TestEqual(TEXT("rock elemental armor"), Rock.Armor, 4.0f, 0.001f);
	TestEqual(TEXT("rock elemental damage"), Rock.AttackDamage, 5.0f, 0.001f);
	TestEqual(TEXT("rock elemental speed"), Rock.MoveSpeed, 110.0f, 0.001f);
	TestFalse(TEXT("rock elemental does not burn in sunlight"), Rock.bBurnsInSunlight);
	TestFalse(TEXT("rock elemental uses the generic melee scheduler"), Rock.bUseCustomBehavior);
	TestTrue(TEXT("rock elemental drops cobblestone and iron"), Rock.Drops.Num() >= 2);

	const FMobDefinition Eye = FMobDefinition::GetDefaultDefinition(EMobType::EyeElemental);
	TestTrue(TEXT("eye elemental auto-detects as an eye elemental"), Eye.MobType == EMobType::EyeElemental);
	TestEqual(TEXT("eye elemental health"), Eye.MaxHealth, 30.0f, 0.001f);
	TestEqual(TEXT("eye elemental armor"), Eye.Armor, 2.0f, 0.001f);
	TestEqual(TEXT("eye elemental detection range"), Eye.DetectionRange, 3200.0f, 0.001f);
	TestEqual(TEXT("eye elemental laser range"), Eye.AttackRange, 2400.0f, 0.001f);
	TestTrue(TEXT("eye elemental owns its movement and attack logic"), Eye.bUseCustomBehavior);
	TestTrue(TEXT("eye elemental is flagged as ranged"), Eye.bIsRanged);
	TestFalse(TEXT("eye elemental does not burn in sunlight"), Eye.bBurnsInSunlight);
	TestTrue(TEXT("eye elemental drops a stone shell and a crystal"), Eye.Drops.Num() >= 2);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMobControllerStateTreeTest,
	"Lamplighter.Mobs.ControllerHasNoUnconfiguredStateTree",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMobControllerStateTreeTest::RunTest(const FString& Parameters)
{
	// No StateTree asset is authored yet. Creating UStateTreeAIComponent without one produces
	// "State Tree asset is not set" and "Could not find context actor" every time a mob spawns,
	// so the controller must not create it until a configured tree exists.
	const AMobAIController* ControllerCDO = GetDefault<AMobAIController>();
	TestNotNull(TEXT("mob AI controller CDO"), ControllerCDO);
	if (ControllerCDO)
	{
		TestNull(TEXT("no unconfigured StateTree component"),
			ControllerCDO->FindComponentByClass<UStateTreeAIComponent>());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEyeStoneOrbitTest,
	"Lamplighter.Mobs.EyeStoneOrbit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEyeStoneOrbitTest::RunTest(const FString& Parameters)
{
	FEyeStoneOrbitSettings Fast;
	Fast.YawSpeedDegrees = 20.0f;
	Fast.PhaseOffset = 0.0f;
	Fast.BobAmplitude = 5.0f;
	Fast.BobFrequency = 0.5f;
	Fast.TiltAmplitudeDegrees = 4.0f;
	Fast.TiltFrequency = 0.25f;

	FEyeStoneOrbitSettings Reverse = Fast;
	Reverse.YawSpeedDegrees = -18.0f;

	// Two stones with different signed speeds must diverge instead of moving as one shell.
	const FRotator FastAtFour = AEyeElementalCharacter::ComputeStoneOrbitRotation(4.0f, Fast);
	const FRotator ReverseAtFour = AEyeElementalCharacter::ComputeStoneOrbitRotation(4.0f, Reverse);
	TestEqual(TEXT("fast stone yaw after 4 s"), static_cast<float>(FastAtFour.Yaw), 80.0f, 0.01f);
	TestEqual(TEXT("reverse stone yaw after 4 s"), static_cast<float>(ReverseAtFour.Yaw), -72.0f, 0.01f);
	TestTrue(TEXT("stones are asynchronous"), FMath::Abs(FastAtFour.Yaw - ReverseAtFour.Yaw) > 100.0f);

	// Tilt stays inside its configured amplitude.
	for (int32 Step = 0; Step <= 40; ++Step)
	{
		const FRotator Rotation = AEyeElementalCharacter::ComputeStoneOrbitRotation(Step * 0.25f, Fast);
		TestTrue(TEXT("pitch stays within the tilt amplitude"),
			FMath::Abs(Rotation.Pitch) <= Fast.TiltAmplitudeDegrees + KINDA_SMALL_NUMBER);
		TestTrue(TEXT("roll stays within the tilt amplitude"),
			FMath::Abs(Rotation.Roll) <= Fast.TiltAmplitudeDegrees + KINDA_SMALL_NUMBER);
	}

	// Bob reaches its amplitude a quarter period in and returns to zero at half a period.
	TestEqual(TEXT("bob at the first quarter period"), AEyeElementalCharacter::ComputeStoneBobOffset(0.5f, Fast), 5.0f, 0.01f);
	TestEqual(TEXT("bob at the half period"), AEyeElementalCharacter::ComputeStoneBobOffset(1.0f, Fast), 0.0f, 0.01f);
	TestEqual(TEXT("bob at rest"), AEyeElementalCharacter::ComputeStoneBobOffset(0.0f, Fast), 0.0f, 0.01f);

	return true;
}
