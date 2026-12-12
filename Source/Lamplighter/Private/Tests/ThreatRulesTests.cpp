// LAMPLIGHTER - inventory threat tell rules.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "UI/ThreatRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FThreatRulesTest,
	"Lamplighter.UI.ThreatRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FThreatRulesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("close Angel is a threat"), LamplighterUI::IsThreatInRange(0.0f));
	TestTrue(TEXT("Angel at 14.9 blocks is a threat"), LamplighterUI::IsThreatInRange(14.9f));
	TestFalse(TEXT("Angel at 15 blocks is outside"), LamplighterUI::IsThreatInRange(15.0f));
	TestFalse(TEXT("Angel at 40 blocks is outside"), LamplighterUI::IsThreatInRange(40.0f));
	TestFalse(TEXT("negative distance is invalid"), LamplighterUI::IsThreatInRange(-1.0f));

	for (int32 Sample = 0; Sample < 8; ++Sample)
	{
		const float Pulse = LamplighterUI::ComputeThreatPulse(static_cast<double>(Sample) * 0.1);
		TestTrue(TEXT("pulse stays normalized"), Pulse >= 0.0f && Pulse <= 1.0f);
	}
	TestNotEqual(TEXT("pulse changes over time"),
		LamplighterUI::ComputeThreatPulse(0.0),
		LamplighterUI::ComputeThreatPulse(0.3));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
