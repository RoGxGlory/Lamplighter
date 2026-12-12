// LAMPLIGHTER - item pickup identity tests (ITEM-02a).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "BlockItemPickup.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FItemPickupInitializationTest,
	"Lamplighter.Items.PickupInitialization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemPickupInitializationTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the item pickup test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	ABlockItemPickup* Pickup = World ? World->SpawnActor<ABlockItemPickup>() : nullptr;
	TestNotNull(TEXT("pickup spawned"), Pickup);
	if (!Pickup)
	{
		return false;
	}

	Pickup->InitializePickupById(1001, 5);
	TestEqual(TEXT("non-block item id"), Pickup->ItemID, 1001);
	TestEqual(TEXT("non-block display block is the icon proxy"),
		static_cast<int32>(Pickup->BlockID), 7);
	TestEqual(TEXT("count"), Pickup->ItemCount, 5);
	TestEqual(TEXT("max stack from the registry"), Pickup->MaxStackSize, 64);

	Pickup->InitializePickup(4, 3);
	TestEqual(TEXT("legacy block pickup maps to its item id"), Pickup->ItemID, 4);
	TestEqual(TEXT("legacy block pickup keeps its block"), static_cast<int32>(Pickup->BlockID), 4);
	TestEqual(TEXT("legacy count"), Pickup->ItemCount, 3);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
