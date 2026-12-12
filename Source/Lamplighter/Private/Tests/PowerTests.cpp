// LAMPLIGHTER - generator fuel and local power-field rules.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Power/PowerRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPowerRulesTest,
	"Lamplighter.Power.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPowerRulesTest::RunTest(const FString& Parameters)
{
	const FIntVector Generator(10, 20, 30);

	TestTrue(TEXT("lamp at the generator is powered"),
		LamplighterPower::IsInPowerField(Generator, Generator, 8));
	TestTrue(TEXT("lamp eight blocks away is powered"),
		LamplighterPower::IsInPowerField(FIntVector(18, 20, 30), Generator, 8));
	TestTrue(TEXT("diagonal corner is powered at radius 8"),
		LamplighterPower::IsInPowerField(FIntVector(18, 28, 38), Generator, 8));
	TestFalse(TEXT("lamp nine blocks away is not powered"),
		LamplighterPower::IsInPowerField(FIntVector(19, 20, 30), Generator, 8));
	TestTrue(TEXT("negative coordinates work"),
		LamplighterPower::IsInPowerField(FIntVector(-2, -2, -2), FIntVector(-10, -10, -10), 8));

	const FIntVector Lamp(0, 0, 0);
	TestEqual(TEXT("lamp centre is level 15"), LamplighterPower::GetLampLightAt(Lamp, Lamp), 15);
	TestEqual(TEXT("one block away is level 14"),
		LamplighterPower::GetLampLightAt(FIntVector(1, 0, 0), Lamp), 14);
	TestEqual(TEXT("eight blocks away is still safe at level 7"),
		LamplighterPower::GetLampLightAt(FIntVector(0, 8, 0), Lamp), 7);
	TestEqual(TEXT("nine blocks away is dark"),
		LamplighterPower::GetLampLightAt(FIntVector(0, 9, 0), Lamp), 0);
	TestEqual(TEXT("diagonal distance uses the longest axis"),
		LamplighterPower::GetLampLightAt(FIntVector(4, 3, 2), Lamp), 11);

	FGeneratorTickResult Result = LamplighterPower::TickGenerator(false, 0.0f, 1.0f, true, 80.0f);
	TestTrue(TEXT("idle generator starts with fuel"), Result.bActive);
	TestTrue(TEXT("starting consumes one fuel"), Result.bConsumeFuel);
	TestEqual(TEXT("starting fills the burn budget"), Result.BurnRemaining, 80.0f, 0.001f);

	Result = LamplighterPower::TickGenerator(true, 10.0f, 3.0f, true, 80.0f);
	TestTrue(TEXT("burning generator stays online"), Result.bActive);
	TestFalse(TEXT("burning does not consume fuel early"), Result.bConsumeFuel);
	TestEqual(TEXT("burn time decreases"), Result.BurnRemaining, 7.0f, 0.001f);

	Result = LamplighterPower::TickGenerator(true, 1.0f, 2.0f, true, 80.0f);
	TestTrue(TEXT("refuelled generator stays online"), Result.bActive);
	TestTrue(TEXT("empty burn budget consumes fuel"), Result.bConsumeFuel);
	TestEqual(TEXT("refuel resets the budget"), Result.BurnRemaining, 80.0f, 0.001f);

	Result = LamplighterPower::TickGenerator(true, 1.0f, 2.0f, false, 80.0f);
	TestFalse(TEXT("generator goes offline without fuel"), Result.bActive);
	TestFalse(TEXT("no fuel means no consumption"), Result.bConsumeFuel);
	TestEqual(TEXT("offline burn budget is zero"), Result.BurnRemaining, 0.0f, 0.001f);

	TSet<FIntVector> Cables;
	Cables.Add(FIntVector(1, 0, 0));
	Cables.Add(FIntVector(2, 0, 0));
	Cables.Add(FIntVector(3, 0, 0));
	Cables.Add(FIntVector(10, 0, 0));
	TArray<FIntVector> Sources;
	Sources.Add(FIntVector(0, 0, 0));
	TSet<FIntVector> Powered;
	TestEqual(TEXT("three connected cables are powered"),
		LamplighterPower::FloodPoweredCables(Cables, Sources, Powered), 3);
	TestTrue(TEXT("far cable is powered"), Powered.Contains(FIntVector(3, 0, 0)));
	TestFalse(TEXT("disconnected cable stays dark"), Powered.Contains(FIntVector(10, 0, 0)));
	Sources.Add(FIntVector(11, 0, 0));
	TestEqual(TEXT("a second source powers the disconnected segment"),
		LamplighterPower::FloodPoweredCables(Cables, Sources, Powered), 4);

	float Charge = LamplighterPower::TickBatteryCharge(0.0f, 10.0f, true, false);
	TestEqual(TEXT("battery charges at 5 seconds per second"), Charge, 50.0f, 0.001f);
	Charge = LamplighterPower::TickBatteryCharge(Charge, 1000.0f, true, false);
	TestEqual(TEXT("battery charge clamps at capacity"), Charge, 600.0f, 0.001f);
	Charge = LamplighterPower::TickBatteryCharge(Charge, 10.0f, false, true);
	TestEqual(TEXT("battery drains at 1 second per second"), Charge, 590.0f, 0.001f);
	Charge = LamplighterPower::TickBatteryCharge(Charge, 1000.0f, false, true);
	TestEqual(TEXT("battery discharge floors at zero"), Charge, 0.0f, 0.001f);
	Charge = LamplighterPower::TickBatteryCharge(200.0f, 5.0f, true, true);
	TestEqual(TEXT("charging wins over discharging"), Charge, 225.0f, 0.001f);

	// EU accounting and shedding.
	TestEqual(TEXT("generator output powers five lamps"),
		LamplighterPower::AllocateLampSupply(8, LamplighterPower::GeneratorOutputEUPerSecond), 5);
	TestEqual(TEXT("one battery supplies three lamps"),
		LamplighterPower::AllocateLampSupply(
			8, LamplighterPower::BatteryDischargeLimitEUPerSecond), 3);
	TestEqual(TEXT("generator plus one battery supplies eight lamps"),
		LamplighterPower::AllocateLampSupply(
			10,
			LamplighterPower::GeneratorOutputEUPerSecond
				+ LamplighterPower::BatteryDischargeLimitEUPerSecond), 8);
	TestEqual(TEXT("partial supply sheds the extra lamp"),
		LamplighterPower::AllocateLampSupply(4, 3.5f), 3);
	TestEqual(TEXT("no supply sheds every lamp"),
		LamplighterPower::AllocateLampSupply(4, 0.0f), 0);
	TestEqual(TEXT("negative supply is ignored"),
		LamplighterPower::AllocateLampSupply(4, -2.0f), 0);

	Charge = LamplighterPower::TickBatteryCharge(
		100.0f, 2.0f, false, true, LamplighterPower::BatteryCapacityEU, 5.0f, 2.5f);
	TestEqual(TEXT("battery drains at the allocated circuit draw"), Charge, 95.0f, 0.001f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
