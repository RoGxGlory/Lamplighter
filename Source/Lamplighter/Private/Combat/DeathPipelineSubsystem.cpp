#include "Combat/DeathPipelineSubsystem.h"

#include "GameFramework/Actor.h"

DEFINE_LOG_CATEGORY_STATIC(LogLamplighterDeath, Log, All);

void UDeathPipelineSubsystem::ReportDeath(const FDeathEvent& Event)
{
	if (!Event.Victim)
	{
		UE_LOG(LogLamplighterDeath, Warning, TEXT("Ignored a death event with no victim."));
		return;
	}

	++DeathCount;
	UE_LOG(LogLamplighterDeath, Log,
		TEXT("Death #%d: victim=%s killer=%s type=%s player=%s"),
		DeathCount,
		*Event.Victim->GetName(),
		Event.Killer ? *Event.Killer->GetName() : TEXT("None"),
		*LamplighterCombat::GetDamageTag(Event.DamageType).ToString(),
		Event.bWasPlayer ? TEXT("yes") : TEXT("no"));

	OnDeathEvent.Broadcast(Event);
	OnDeathEventNative.Broadcast(Event);
}
