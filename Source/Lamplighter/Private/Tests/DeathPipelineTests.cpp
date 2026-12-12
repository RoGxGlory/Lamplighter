// LAMPLIGHTER - unified death pipeline automation tests.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemGlobals.h"
#include "Combat/DeathPipelineSubsystem.h"
#include "Engine/World.h"
#include "MobCharacter.h"
#include "PlayerVitalSystem.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDeathPipelineMobTest,
	"Lamplighter.Combat.DeathPipelineMob",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDeathPipelineMobTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the death pipeline test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	UDeathPipelineSubsystem* Deaths = World
		? World->GetSubsystem<UDeathPipelineSubsystem>()
		: nullptr;
	TestNotNull(TEXT("death pipeline subsystem exists"), Deaths);
	if (!World || !Deaths)
	{
		return false;
	}

	TArray<FDeathEvent> Events;
	const FDelegateHandle Handle = Deaths->OnDeathEventNative.AddLambda(
		[&Events](const FDeathEvent& Event) { Events.Add(Event); });

	UAbilitySystemGlobals::Get().InitGlobalData();

	AMobCharacter* Mob = World->SpawnActor<AMobCharacter>();
	TestNotNull(TEXT("mob spawned"), Mob);
	if (!Mob)
	{
		return false;
	}
	Mob->InitializeMob(EMobType::RockElemental, nullptr);

	AActor* Killer = World->SpawnActor<AActor>();
	TestNotNull(TEXT("killer spawned"), Killer);

	// A natural despawn destroys the actor without calling HandleDeath. It must not report
	// a death and must not produce loot or XP through this path.
	AMobCharacter* Despawned = World->SpawnActor<AMobCharacter>();
	TestNotNull(TEXT("despawn mob spawned"), Despawned);
	if (Despawned)
	{
		Despawned->InitializeMob(EMobType::Spider, nullptr);
		Despawned->Destroy();
	}
	TestEqual(TEXT("despawn is not a death"), Events.Num(), 0);
	TestEqual(TEXT("despawn is not counted"), Deaths->GetDeathCount(), 0);

	FDamageContext Lethal(1000.0f, EDamageType::Melee, Killer);
	Mob->ApplyMobDamageContext(Lethal);

	TestEqual(TEXT("one death event for one death"), Events.Num(), 1);
	TestEqual(TEXT("subsystem counts the death"), Deaths->GetDeathCount(), 1);
	if (Events.Num() == 1)
	{
		const FDeathEvent& Event = Events[0];
		TestEqual(TEXT("victim is the mob"), Event.Victim.Get(), static_cast<AActor*>(Mob));
		TestEqual(TEXT("killer is preserved"), Event.Killer.Get(), Killer);
		TestTrue(TEXT("damage type is preserved"), Event.DamageType == EDamageType::Melee);
		TestFalse(TEXT("mob death is not a player death"), Event.bWasPlayer);
		TestTrue(TEXT("death location matches the mob"), Event.Location.Equals(Mob->GetActorLocation()));
		TestTrue(TEXT("death carries a world time"), Event.WorldTime >= 0.0);
	}

	// The mob is already dead: a second lethal hit must not report again.
	Mob->ApplyMobDamageContext(Lethal);
	TestEqual(TEXT("dead mob does not report twice"), Events.Num(), 1);
	TestEqual(TEXT("dead mob is counted once"), Deaths->GetDeathCount(), 1);

	Deaths->OnDeathEventNative.Remove(Handle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDeathPipelinePlayerTest,
	"Lamplighter.Combat.DeathPipelinePlayer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDeathPipelinePlayerTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the player death pipeline test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	UDeathPipelineSubsystem* Deaths = World
		? World->GetSubsystem<UDeathPipelineSubsystem>()
		: nullptr;
	TestNotNull(TEXT("death pipeline subsystem exists"), Deaths);
	if (!World || !Deaths)
	{
		return false;
	}

	TArray<FDeathEvent> Events;
	const FDelegateHandle Handle = Deaths->OnDeathEventNative.AddLambda(
		[&Events](const FDeathEvent& Event) { Events.Add(Event); });

	UClass* PlayerClass = StaticLoadClass(
		APawn::StaticClass(),
		nullptr,
		TEXT("/Game/Variant_Horror/Blueprints/BP_HorrorCharacter.BP_HorrorCharacter_C"));
	TestNotNull(TEXT("horror player Blueprint loads"), PlayerClass);
	if (!PlayerClass)
	{
		return false;
	}

	APawn* Player = World->SpawnActor<APawn>(PlayerClass, FTransform::Identity);
	TestNotNull(TEXT("player spawns"), Player);
	if (!Player)
	{
		return false;
	}

	UPlayerVitalSystem* Vitals = Player->FindComponentByClass<UPlayerVitalSystem>();
	TestNotNull(TEXT("player has a vital system"), Vitals);
	if (!Vitals)
	{
		return false;
	}
	Vitals->bAutoRespawn = false;

	Vitals->Kill();
	TestEqual(TEXT("one player death event"), Events.Num(), 1);
	TestEqual(TEXT("subsystem counts the player death"), Deaths->GetDeathCount(), 1);
	if (Events.Num() == 1)
	{
		TestEqual(TEXT("player is the victim"), Events[0].Victim.Get(), static_cast<AActor*>(Player));
		TestTrue(TEXT("event marks a player death"), Events[0].bWasPlayer);
		TestTrue(TEXT("Kill uses the generic category"), Events[0].DamageType == EDamageType::Generic);
	}

	// The same pawn can die again after a respawn; the pipeline must not suppress it.
	Vitals->Respawn(FVector(0.0f, 0.0f, 200.0f));
	Vitals->Kill();
	TestEqual(TEXT("a respawned player reports a second death"), Events.Num(), 2);
	TestEqual(TEXT("subsystem counts both deaths"), Deaths->GetDeathCount(), 2);

	Deaths->OnDeathEventNative.Remove(Handle);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
