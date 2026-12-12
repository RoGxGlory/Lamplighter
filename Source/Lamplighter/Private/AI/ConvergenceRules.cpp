#include "AI/ConvergenceRules.h"

int32 LamplighterConvergence::ComputeConvergenceStrength(const int32 NightsElapsed)
{
	return FMath::Clamp(1 + NightsElapsed / 3, 1, MaxConvergenceStrength);
}

FName LamplighterConvergence::GetConvergenceNestId()
{
	return TEXT("Convergence");
}
