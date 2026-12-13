#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CraftingSmeltingSystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCraftingRegistryTest,
	"Lamplighter.Crafting.RecipeAndFuelTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCraftingRegistryTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Coal ore burns for 80 s"), UCraftingSmeltingSystem::GetFuelBurnDuration(27), 80.0f);
	TestEqual(TEXT("Wood log burns for 15 s"), UCraftingSmeltingSystem::GetFuelBurnDuration(5), 15.0f);
	TestEqual(TEXT("Wood planks burn for 10 s"), UCraftingSmeltingSystem::GetFuelBurnDuration(6), 10.0f);
	TestEqual(TEXT("Furnace block is not fuel"), UCraftingSmeltingSystem::GetFuelBurnDuration(16), 0.0f);

	TestEqual(TEXT("Iron ore -> iron block proxy"), static_cast<int32>(UCraftingSmeltingSystem::GetSmeltResult(7)), 8);
	TestEqual(TEXT("Gold ore -> gold block proxy"), static_cast<int32>(UCraftingSmeltingSystem::GetSmeltResult(9)), 10);
	TestEqual(TEXT("Sand -> glass"), static_cast<int32>(UCraftingSmeltingSystem::GetSmeltResult(18)), 21);
	TestEqual(TEXT("Cobblestone -> stone"), static_cast<int32>(UCraftingSmeltingSystem::GetSmeltResult(3)), 4);
	TestEqual(TEXT("Wood log -> coal proxy"), static_cast<int32>(UCraftingSmeltingSystem::GetSmeltResult(5)), 27);
	TestEqual(TEXT("Furnace is not smeltable"), static_cast<int32>(UCraftingSmeltingSystem::GetSmeltResult(16)), 0);

	UCraftingSmeltingSystem* System = NewObject<UCraftingSmeltingSystem>(GetTransientPackage());
	TestFalse(TEXT("Furnace input rejects a non-smeltable block"), System->LoadFurnaceInput(16, 1));
	TestFalse(TEXT("Furnace fuel rejects a non-fuel block"), System->LoadFurnaceFuel(16, 1));
	TestTrue(TEXT("Furnace accepts iron ore"), System->LoadFurnaceInput(7, 2));
	TestFalse(TEXT("Furnace rejects a second input type"), System->LoadFurnaceInput(9, 1));
	TestTrue(TEXT("Furnace accepts coal ore"), System->LoadFurnaceFuel(27, 1));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FItemIdSmeltingTest,
	"Lamplighter.Crafting.ItemIdRecipes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemIdSmeltingTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Iron ore -> iron ingot"), UCraftingSmeltingSystem::GetSmeltResultItem(7), 1001);
	TestEqual(TEXT("Gold ore -> gold ingot"), UCraftingSmeltingSystem::GetSmeltResultItem(9), 1002);
	TestEqual(TEXT("Wood log -> charcoal"), UCraftingSmeltingSystem::GetSmeltResultItem(5), 1006);
	TestEqual(TEXT("Coal ore -> coal"), UCraftingSmeltingSystem::GetSmeltResultItem(27), 1005);
	TestEqual(TEXT("Sand -> glass"), UCraftingSmeltingSystem::GetSmeltResultItem(18), 21);
	TestEqual(TEXT("Cobblestone -> stone"), UCraftingSmeltingSystem::GetSmeltResultItem(3), 4);
	TestEqual(TEXT("Furnace is not smeltable"), UCraftingSmeltingSystem::GetSmeltResultItem(16), 0);

	TestEqual(TEXT("Coal item burns 80 s"), UCraftingSmeltingSystem::GetFuelBurnSecondsItem(1005), 80.0f);
	TestEqual(TEXT("Charcoal burns 80 s"), UCraftingSmeltingSystem::GetFuelBurnSecondsItem(1006), 80.0f);
	TestEqual(TEXT("Wood log burns 15 s"), UCraftingSmeltingSystem::GetFuelBurnSecondsItem(5), 15.0f);
	TestFalse(TEXT("Furnace block is not fuel"), UCraftingSmeltingSystem::IsValidFuelItem(16));

	UCraftingSmeltingSystem* System = NewObject<UCraftingSmeltingSystem>(GetTransientPackage());
	int32 OutItem = 0;
	FString Message;
	TestTrue(TEXT("Iron ore smelts with coal"), System->SmeltItemById(7, 1005, OutItem, Message));
	TestEqual(TEXT("Smelt output is an iron ingot"), OutItem, 1001);

	TestTrue(TEXT("Gold ore smelts on the same fuel unit"),
		System->SmeltItemById(9, 1005, OutItem, Message));
	TestEqual(TEXT("Smelt output is a gold ingot"), OutItem, 1002);

	TestFalse(TEXT("Furnace block does not smelt"), System->SmeltItemById(16, 1005, OutItem, Message));
	TestEqual(TEXT("Invalid input clears the output"), OutItem, 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FItemFurnaceTest,
	"Lamplighter.Crafting.ItemFurnace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemFurnaceTest::RunTest(const FString& Parameters)
{
	UCraftingSmeltingSystem* System = NewObject<UCraftingSmeltingSystem>(GetTransientPackage());
	TestTrue(TEXT("furnace accepts iron ore"), System->LoadItemFurnaceInput(7, 2));
	TestTrue(TEXT("furnace accepts coal"), System->LoadItemFurnaceFuel(1005, 1));
	TestFalse(TEXT("furnace rejects a second input type"), System->LoadItemFurnaceInput(9, 1));
	TestFalse(TEXT("furnace rejects a non-fuel item"), System->LoadItemFurnaceFuel(16, 1));

	System->TickItemFurnace(7.9f);
	TestEqual(TEXT("no item before the cook time"), System->ItemOutputCount, 0);
	TestEqual(TEXT("input untouched before the cook time"), System->ItemInputCount, 2);

	System->TickItemFurnace(0.2f);
	TestEqual(TEXT("one iron ingot produced"), System->ItemOutputCount, 1);
	TestEqual(TEXT("item output id is an iron ingot"), System->ItemOutputID, 1001);
	TestEqual(TEXT("input decremented"), System->ItemInputCount, 1);

	System->TickItemFurnace(8.0f);
	TestEqual(TEXT("second iron ingot produced"), System->ItemOutputCount, 2);
	TestEqual(TEXT("input empty"), System->ItemInputCount, 0);

	int32 TakenID = 0;
	int32 TakenCount = 0;
	TestTrue(TEXT("item output can be taken"), System->TakeItemFurnaceOutput(TakenID, TakenCount));
	TestEqual(TEXT("taken item id"), TakenID, 1001);
	TestEqual(TEXT("taken count"), TakenCount, 2);

	// A full/different output slot pauses the furnace without consuming input.
	System->AddItemFurnaceOutput(1002, UCraftingSmeltingSystem::ItemFurnaceMaxStack);
	System->LoadItemFurnaceInput(9, 1);
	System->TickItemFurnace(8.0f);
	TestEqual(TEXT("input untouched while the output is full"), System->ItemInputCount, 1);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFurnaceTimeGateTest,
	"Lamplighter.Crafting.FurnaceTimeGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFurnaceTimeGateTest::RunTest(const FString& Parameters)
{
	UCraftingSmeltingSystem* System = NewObject<UCraftingSmeltingSystem>(GetTransientPackage());
	System->LoadFurnaceInput(7, 2);
	System->LoadFurnaceFuel(27, 1);

	// 7.9 s is not enough: no output and the input is untouched.
	System->TickFurnace(7.9f);
	TestEqual(TEXT("No output before the cook time"), System->FurnaceOutputCount, 0);
	TestEqual(TEXT("Input untouched before the cook time"), System->FurnaceInputCount, 2);
	TestTrue(TEXT("Burn timer is advancing"), System->FurnaceBurnTimeRemaining < 80.0f);

	// Crossing 8 s produces exactly one item and carries the burn remainder.
	System->TickFurnace(0.2f);
	TestEqual(TEXT("One item produced"), System->FurnaceOutputCount, 1);
	TestEqual(TEXT("Output is iron block"), static_cast<int32>(System->FurnaceOutputBlockID), 8);
	TestEqual(TEXT("Input decremented"), System->FurnaceInputCount, 1);
	TestTrue(TEXT("Burn remainder carried"), FMath::IsNearlyEqual(System->FurnaceBurnTimeRemaining, 71.9f, 0.05f));

	// A second 8 s window produces the second item, still on the same fuel unit.
	System->TickFurnace(8.0f);
	TestEqual(TEXT("Second item produced"), System->FurnaceOutputCount, 2);
	TestEqual(TEXT("Input empty"), System->FurnaceInputCount, 0);

	uint8 TakenID = 0;
	int32 TakenCount = 0;
	TestTrue(TEXT("Output can be taken"), System->TakeFurnaceOutput(TakenID, TakenCount));
	TestEqual(TEXT("Taken output id"), static_cast<int32>(TakenID), 8);
	TestEqual(TEXT("Taken output count"), TakenCount, 2);
	TestEqual(TEXT("Output slot cleared"), System->FurnaceOutputCount, 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFurnaceOutputPauseTest,
	"Lamplighter.Crafting.FurnacePausesWhenOutputFull",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFurnaceOutputPauseTest::RunTest(const FString& Parameters)
{
	UCraftingSmeltingSystem* System = NewObject<UCraftingSmeltingSystem>(GetTransientPackage());
	System->LoadFurnaceInput(18, 2); // Sand -> Glass
	System->LoadFurnaceFuel(6, 1);   // One plank: 10 s

	// Fill the output slot to its limit, then verify cooking is paused and no fuel is spent.
	System->FurnaceOutputBlockID = 21;
	System->FurnaceOutputCount = UCraftingSmeltingSystem::FurnaceMaxStackSize;

	System->TickFurnace(30.0f);
	TestEqual(TEXT("Input untouched while output is full"), System->FurnaceInputCount, 2);
	TestEqual(TEXT("Fuel untouched while output is full"), System->FurnaceFuelCount, 1);

	// Emptying the slot lets the furnace resume with the same fuel unit.
	uint8 TakenID = 0;
	int32 TakenCount = 0;
	System->TakeFurnaceOutput(TakenID, TakenCount);
	System->TickFurnace(8.0f);
	TestEqual(TEXT("Smelting resumes after the slot is emptied"), System->FurnaceInputCount, 1);
	TestEqual(TEXT("Glass produced"), static_cast<int32>(System->FurnaceOutputBlockID), 21);
	TestEqual(TEXT("Fuel was consumed on resume"), System->FurnaceFuelCount, 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFurnaceCarryOverTest,
	"Lamplighter.Crafting.FurnaceCarriesPartialBurn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFurnaceCarryOverTest::RunTest(const FString& Parameters)
{
	UCraftingSmeltingSystem* System = NewObject<UCraftingSmeltingSystem>(GetTransientPackage());
	System->LoadFurnaceInput(3, 3); // Cobblestone -> Stone
	System->LoadFurnaceFuel(5, 1);  // One log: 15 s = 1 item + 7 s carry-over

	System->TickFurnace(8.0f);
	TestEqual(TEXT("First item produced"), System->FurnaceInputCount, 2);
	TestTrue(TEXT("Seven seconds of burn remain"), FMath::IsNearlyEqual(System->FurnaceBurnTimeRemaining, 7.0f, 0.05f));

	// 7 s advances 7/8 of the next item and exhausts the log without producing anything.
	System->TickFurnace(7.0f);
	TestEqual(TEXT("No item without a full cook"), System->FurnaceInputCount, 2);
	TestTrue(TEXT("Progress carried across the fuel boundary"), System->FurnaceSmeltProgress > 0.8f);

	// A second log restarts the timer and completes the in-flight item.
	System->LoadFurnaceFuel(5, 1);
	System->TickFurnace(1.1f);
	TestEqual(TEXT("Second item produced after refuelling"), System->FurnaceInputCount, 1);
	TestEqual(TEXT("Output has two stone"), System->FurnaceOutputCount, 2);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPerVoxelFurnaceTest,
	"Lamplighter.Crafting.PerVoxelFurnaces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPerVoxelFurnaceTest::RunTest(const FString& Parameters)
{
	UCraftingSmeltingSystem* System = NewObject<UCraftingSmeltingSystem>(GetTransientPackage());
	const FIntVector VoxelA(10, 20, 30);
	const FIntVector VoxelB(-5, 7, 70);

	System->FindOrCreateItemFurnace(VoxelA);
	System->FindOrCreateItemFurnace(VoxelB);
	FItemFurnaceState& FurnaceA = System->FindOrCreateItemFurnace(VoxelA);
	FItemFurnaceState& FurnaceB = System->FindOrCreateItemFurnace(VoxelB);
	TestTrue(TEXT("iron input loads in furnace A"),
		System->LoadItemFurnaceInput(FurnaceA, 7, 2));
	TestTrue(TEXT("coal loads in furnace A"),
		System->LoadItemFurnaceFuel(FurnaceA, 1005, 1));
	TestTrue(TEXT("gold input loads in furnace B"),
		System->LoadItemFurnaceInput(FurnaceB, 9, 1));
	TestTrue(TEXT("coal loads in furnace B"),
		System->LoadItemFurnaceFuel(FurnaceB, 1005, 1));

	System->TickItemFurnaces(8.0f);
	TestEqual(TEXT("furnace A produces iron"), FurnaceA.OutputID, 1001);
	TestEqual(TEXT("furnace A output count"), FurnaceA.OutputCount, 1);
	TestEqual(TEXT("furnace A keeps one ore"), FurnaceA.InputCount, 1);
	TestEqual(TEXT("furnace B produces gold"), FurnaceB.OutputID, 1002);
	TestEqual(TEXT("furnace B output count"), FurnaceB.OutputCount, 1);
	TestEqual(TEXT("furnace B input is consumed"), FurnaceB.InputCount, 0);

	TestNotNull(TEXT("furnace A is addressable"), System->FindItemFurnace(VoxelA));
	TestTrue(TEXT("furnace A can be removed"), System->RemoveItemFurnace(VoxelA));
	TestNull(TEXT("furnace A is gone"), System->FindItemFurnace(VoxelA));
	TestNotNull(TEXT("furnace B survives"), System->FindItemFurnace(VoxelB));

	// v6 migration: an unbound legacy state applies to the first created furnace.
	FItemFurnaceState Legacy;
	Legacy.InputID = 7;
	Legacy.InputCount = 3;
	System->SetPendingLegacyFurnace(Legacy);
	FItemFurnaceState& Migrated = System->FindOrCreateItemFurnace(FIntVector(1, 1, 70));
	TestEqual(TEXT("legacy furnace input migrated"), Migrated.InputCount, 3);
	FItemFurnaceState& Fresh = System->FindOrCreateItemFurnace(FIntVector(2, 2, 70));
	TestTrue(TEXT("legacy state is applied only once"), Fresh.IsEmpty());

	System->ClearItemFurnaces();
	TestEqual(TEXT("clear removes every furnace"), System->GetAllItemFurnaces().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFurnaceConservationTest,
	"Lamplighter.Crafting.FurnaceConservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFurnaceConservationTest::RunTest(const FString& Parameters)
{
	UCraftingSmeltingSystem* System = NewObject<UCraftingSmeltingSystem>(GetTransientPackage());
	const int32 OreUnits = 7;
	TestTrue(TEXT("load seven iron ore"), System->LoadItemFurnaceInput(7, OreUnits));
	TestTrue(TEXT("load three coal"), System->LoadItemFurnaceFuel(1005, 3));
	const int32 FuelStart = System->ItemFuelCount;

	for (int32 Cook = 1; Cook <= OreUnits; ++Cook)
	{
		System->TickItemFurnace(8.0f);
		TestEqual(*FString::Printf(TEXT("iron units conserved after cook %d"), Cook),
			System->ItemInputCount + System->ItemOutputCount, OreUnits);
		TestTrue(*FString::Printf(TEXT("fuel never increases after cook %d"), Cook),
			System->ItemFuelCount <= FuelStart);
		TestTrue(*FString::Printf(TEXT("output never exceeds the ore after cook %d"), Cook),
			System->ItemOutputCount <= OreUnits);
	}

	TestEqual(TEXT("every ore produced one ingot"), System->ItemOutputCount, OreUnits);
	TestEqual(TEXT("input is empty"), System->ItemInputCount, 0);

	// A tick with an empty input must not create a free ingot or consume fuel for nothing.
	const int32 FuelBeforeIdle = System->ItemFuelCount;
	System->TickItemFurnace(8.0f);
	TestEqual(TEXT("empty input cannot create output"), System->ItemOutputCount, OreUnits);
	TestEqual(TEXT("empty input does not burn fuel"), System->ItemFuelCount, FuelBeforeIdle);

	int32 TakenID = 0;
	int32 TakenCount = 0;
	TestTrue(TEXT("output can be taken"), System->TakeItemFurnaceOutput(TakenID, TakenCount));
	TestEqual(TEXT("taken iron id"), TakenID, 1001);
	TestEqual(TEXT("taken iron count conserves the ore"), TakenCount, OreUnits);
	TestEqual(TEXT("output is empty after the take"), System->ItemOutputCount, 0);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
