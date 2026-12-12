// LAMPLIGHTER - combat cue rule and impact actor tests.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/UserWidget.h"
#include "Combat/CombatCueRules.h"
#include "Combat/CombatCueSubsystem.h"
#include "Combat/HitCueActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PlayerVitalSystem.h"
#include "Tests/AutomationCommon.h"
#include "UI/CombatFeedbackWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCombatCueRulesTest,
	"Lamplighter.Combat.CueRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatCueRulesTest::RunTest(const FString& Parameters)
{
	const FCombatCueSpec Generic = LamplighterCombat::MakeCueSpec(EDamageType::Generic);
	const FCombatCueSpec Fire = LamplighterCombat::MakeCueSpec(EDamageType::Fire);
	const FCombatCueSpec Poison = LamplighterCombat::MakeCueSpec(EDamageType::Poison);
	const FCombatCueSpec Magic = LamplighterCombat::MakeCueSpec(EDamageType::Magic);
	const FCombatCueSpec Explosion = LamplighterCombat::MakeCueSpec(EDamageType::Explosion);
	const FCombatCueSpec Lethal = LamplighterCombat::MakeCueSpec(EDamageType::Melee, true);
	const FCombatCueSpec Melee = LamplighterCombat::MakeCueSpec(EDamageType::Melee, false);

	TestTrue(TEXT("fire reads warm"), Fire.Color.R > Fire.Color.B);
	TestTrue(TEXT("poison reads green"), Poison.Color.G > Poison.Color.R);
	TestTrue(TEXT("magic reads violet"), Magic.Color.B > Magic.Color.G);
	TestTrue(TEXT("explosion is the strongest shake"), Explosion.ShakeScale > Melee.ShakeScale);
	TestTrue(TEXT("lethal hits shake harder"), Lethal.ShakeScale > Melee.ShakeScale);
	TestTrue(TEXT("lethal hits flash brighter"), Lethal.LightIntensity > Melee.LightIntensity);
	TestTrue(TEXT("generic cue has a valid shake"), Generic.ShakeScale > 0.0f);
	TestTrue(TEXT("generic cue has a valid radius"), Generic.LightRadius > 0.0f);
	TestTrue(TEXT("sound volume stays normalised"), Lethal.SoundVolume <= 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCombatImpactCueTest,
	"Lamplighter.Combat.ImpactCueSpawnsActor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatImpactCueTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the cue test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	UCombatCueSubsystem* Cues = World ? World->GetSubsystem<UCombatCueSubsystem>() : nullptr;
	TestNotNull(TEXT("cue subsystem exists"), Cues);
	if (!World || !Cues)
	{
		return false;
	}

	Cues->PlayImpactCue(FVector(100.0f, 200.0f, 300.0f), EDamageType::Explosion, false);

	TestEqual(TEXT("one impact cue counted"), Cues->GetImpactCueCount(), 1);
	int32 CueActors = 0;
	for (TActorIterator<AHitCueActor> It(World); It; ++It)
	{
		++CueActors;
	}
	TestEqual(TEXT("one impact actor spawned"), CueActors, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCombatHitMarkerEventTest,
	"Lamplighter.Combat.HitMarkerEvent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatHitMarkerEventTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the hit marker test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	UCombatFeedbackWidget* Widget = World
		? CreateWidget<UCombatFeedbackWidget>(World, UCombatFeedbackWidget::StaticClass())
		: nullptr;
	TestNotNull(TEXT("combat feedback widget created"), Widget);
	if (!Widget)
	{
		return false;
	}

	UPlayerVitalSystem* Vitals = NewObject<UPlayerVitalSystem>(Widget);
	TestNotNull(TEXT("test vitals created"), Vitals);
	if (!Vitals)
	{
		return false;
	}

	Widget->BindToVitals(Vitals);
	TestFalse(TEXT("hit marker starts hidden"), Widget->IsHitMarkerActive());

	Vitals->OnPlayerMeleeHit.Broadcast(nullptr, 3.0f, EDamageType::Melee);
	TestTrue(TEXT("melee hit event activates the marker"), Widget->IsHitMarkerActive());

	Widget->BindToVitals(nullptr);
	TestFalse(TEXT("unbinding clears the marker"), Widget->IsHitMarkerActive());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
