#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/ConvergenceRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FConvergenceStrengthTest,
	"Lamplighter.AI.ConvergenceStrength",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FConvergenceStrengthTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("night 0 strength"), LamplighterConvergence::ComputeConvergenceStrength(0), 1);
	TestEqual(TEXT("night 2 strength"), LamplighterConvergence::ComputeConvergenceStrength(2), 1);
	TestEqual(TEXT("night 3 strength"), LamplighterConvergence::ComputeConvergenceStrength(3), 2);
	TestEqual(TEXT("night 6 strength"), LamplighterConvergence::ComputeConvergenceStrength(6), 3);
	TestEqual(TEXT("night 15 strength is capped"), LamplighterConvergence::ComputeConvergenceStrength(15), 6);
	TestEqual(TEXT("late nights stay capped"), LamplighterConvergence::ComputeConvergenceStrength(100), 6);
	TestEqual(TEXT("convergence tag"), LamplighterConvergence::GetConvergenceNestId(), FName(TEXT("Convergence")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
