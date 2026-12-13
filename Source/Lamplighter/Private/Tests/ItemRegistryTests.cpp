// LAMPLIGHTER - item registry and item-id quick slot tests (ITEM-01).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Items/ItemRegistry.h"
#include "QuickSlotsInventorySystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FItemRegistryTest,
	"Lamplighter.Items.Registry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemRegistryTest::RunTest(const FString& Parameters)
{
	const FItemRegistry& Registry = FItemRegistry::Get();

	const FItemDefinition* IronIngot = Registry.Find(1001);
	TestNotNull(TEXT("iron ingot is registered"), IronIngot);
	if (IronIngot)
	{
		TestEqual(TEXT("iron ingot key"), IronIngot->Key, FName(TEXT("iron_ingot")));
		TestEqual(TEXT("iron ingot is not a block"), IronIngot->BlockID, 0);
		TestEqual(TEXT("iron ingot max stack"), IronIngot->MaxStack, 64);
	}
	TestNotNull(TEXT("iron ingot resolves by key"),
		Registry.FindByKey(FName(TEXT("iron_ingot"))));

	const FItemDefinition* Stone = Registry.Find(4);
	TestNotNull(TEXT("stone block is a block item"), Stone);
	if (Stone)
	{
		TestEqual(TEXT("stone maps to block 4"), Stone->BlockID, 4);
		TestEqual(TEXT("stone item id equals block id"), Stone->ItemID, 4);
	}

	TestEqual(TEXT("non-block has no block id"), Registry.GetBlockID(1001), 0);
	TestEqual(TEXT("block item resolves its block"), Registry.GetBlockID(4), 4);
	TestTrue(TEXT("registry contains block and non-block ids"),
		Registry.GetAllItemIDs().Num() >= 38);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickSlotItemIDTest,
	"Lamplighter.Items.QuickSlotItemID",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickSlotItemIDTest::RunTest(const FString& Parameters)
{
	UQuickSlotsInventorySystem::ClearAllQuickSlots();

	FQuickSlotData Ingot;
	Ingot.ItemID = 1001;
	Ingot.ItemCount = 5;
	UQuickSlotsInventorySystem::SetQuickSlotData(0, Ingot);

	FQuickSlotData Stored = UQuickSlotsInventorySystem::GetQuickSlotData(0);
	TestEqual(TEXT("item id survives the write"), Stored.ItemID, 1001);
	TestEqual(TEXT("non-block item has no block mirror"), static_cast<int32>(Stored.BlockID), 0);
	TestEqual(TEXT("count survives the write"), Stored.ItemCount, 5);
	TestEqual(TEXT("item-id getter"), UQuickSlotsInventorySystem::GetQuickSlotItemID(0), 1001);

	FQuickSlotData Block;
	Block.ItemID = 4;
	Block.ItemCount = 3;
	UQuickSlotsInventorySystem::SetQuickSlotData(1, Block);
	Stored = UQuickSlotsInventorySystem::GetQuickSlotData(1);
	TestEqual(TEXT("block item keeps its item id"), Stored.ItemID, 4);
	TestEqual(TEXT("block mirror is resolved"), static_cast<int32>(Stored.BlockID), 4);

	FQuickSlotData Ghost;
	Ghost.ItemID = 1001;
	Ghost.ItemCount = 0;
	UQuickSlotsInventorySystem::SetQuickSlotData(0, Ghost);
	Stored = UQuickSlotsInventorySystem::GetQuickSlotData(0);
	TestTrue(TEXT("zero count clears the slot"), Stored.IsEmpty());
	TestEqual(TEXT("zero count clears the item id"), Stored.ItemID, 0);

	UQuickSlotsInventorySystem::ClearAllQuickSlots();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickSlotRemovalTest,
	"Lamplighter.Items.QuickSlotRemoval",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickSlotRemovalTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("empty stack splits to zero"),
		UQuickSlotsInventorySystem::GetStackSplitCount(0), 0);
	TestEqual(TEXT("single item split stays one"),
		UQuickSlotsInventorySystem::GetStackSplitCount(1), 1);
	TestEqual(TEXT("even stack splits in half"),
		UQuickSlotsInventorySystem::GetStackSplitCount(2), 1);
	TestEqual(TEXT("odd stack rounds up"),
		UQuickSlotsInventorySystem::GetStackSplitCount(3), 2);
	TestEqual(TEXT("seven splits four/three"),
		UQuickSlotsInventorySystem::GetStackSplitCount(7), 4);
	TestEqual(TEXT("full stack splits 32/32"),
		UQuickSlotsInventorySystem::GetStackSplitCount(64), 32);

	UQuickSlotsInventorySystem::ClearAllQuickSlots();

	FQuickSlotData IngotsA;
	IngotsA.ItemID = 1001;
	IngotsA.ItemCount = 5;
	UQuickSlotsInventorySystem::SetQuickSlotData(0, IngotsA);

	FQuickSlotData IngotsB;
	IngotsB.ItemID = 1001;
	IngotsB.ItemCount = 2;
	UQuickSlotsInventorySystem::SetQuickSlotData(1, IngotsB);

	FQuickSlotData Stone;
	Stone.ItemID = 4;
	Stone.ItemCount = 3;
	UQuickSlotsInventorySystem::SetQuickSlotData(2, Stone);

	// No world/HUD in automation: the data path must still remove exactly the requested count.
	TestEqual(TEXT("six ingots removed across two slots"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById(nullptr, 1001, 6), 6);
	TestTrue(TEXT("first slot is empty"), UQuickSlotsInventorySystem::GetQuickSlotData(0).IsEmpty());
	TestEqual(TEXT("second slot keeps the remainder"),
		UQuickSlotsInventorySystem::GetQuickSlotData(1).ItemCount, 1);
	TestEqual(TEXT("stone is untouched"),
		UQuickSlotsInventorySystem::GetQuickSlotData(2).ItemCount, 3);

	TestEqual(TEXT("cannot remove more than present"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById(nullptr, 1001, 5), 1);
	TestTrue(TEXT("ingot slot is now empty"),
		UQuickSlotsInventorySystem::GetQuickSlotData(1).IsEmpty());

	TestEqual(TEXT("stone removal is exact"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById(nullptr, 4, 10), 3);
	TestTrue(TEXT("stone slot is empty"), UQuickSlotsInventorySystem::GetQuickSlotData(2).IsEmpty());

	TestEqual(TEXT("unknown item removes nothing"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById(nullptr, 9999, 1), 0);

	// Slot-specific removal (drag/drop source) must not touch other matching slots.
	UQuickSlotsInventorySystem::ClearAllQuickSlots();
	FQuickSlotData SlotA;
	SlotA.ItemID = 1001;
	SlotA.ItemCount = 5;
	UQuickSlotsInventorySystem::SetQuickSlotData(0, SlotA);
	FQuickSlotData SlotB;
	SlotB.ItemID = 1001;
	SlotB.ItemCount = 2;
	UQuickSlotsInventorySystem::SetQuickSlotData(1, SlotB);
	FQuickSlotData SlotC;
	SlotC.ItemID = 4;
	SlotC.ItemCount = 3;
	UQuickSlotsInventorySystem::SetQuickSlotData(2, SlotC);

	TestEqual(TEXT("slot removal only removes from the requested slot"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventorySlot(nullptr, 1, 1001, 1), 1);
	TestEqual(TEXT("source slot keeps its stack"),
		UQuickSlotsInventorySystem::GetQuickSlotData(0).ItemCount, 5);
	TestEqual(TEXT("target slot keeps the remainder"),
		UQuickSlotsInventorySystem::GetQuickSlotData(1).ItemCount, 1);
	TestEqual(TEXT("wrong item in a slot removes nothing"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventorySlot(nullptr, 0, 4, 1), 0);
	TestEqual(TEXT("slot removal clamps to the stack"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventorySlot(nullptr, 2, 4, 10), 3);
	TestEqual(TEXT("empty/out-of-range slots remove nothing"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventorySlot(nullptr, 8, 1001, 1), 0);

	UQuickSlotsInventorySystem::ClearAllQuickSlots();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FItemConservationTest,
	"Lamplighter.Items.Conservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemConservationTest::RunTest(const FString& Parameters)
{
	UQuickSlotsInventorySystem::ClearAllQuickSlots();

	auto SeedSlot = [](const int32 SlotIndex, const int32 ItemID, const int32 Count)
	{
		FQuickSlotData Data;
		Data.ItemID = ItemID;
		Data.ItemCount = Count;
		UQuickSlotsInventorySystem::SetQuickSlotData(SlotIndex, Data);
	};
	auto TotalOf = [](const int32 ItemID)
	{
		int32 Total = 0;
		for (const FQuickSlotData& Data : UQuickSlotsInventorySystem::GetAllQuickSlots())
		{
			if (Data.ItemID == ItemID)
			{
				Total += Data.ItemCount;
			}
		}
		return Total;
	};

	SeedSlot(0, 1001, 10);
	SeedSlot(1, 1001, 5);
	SeedSlot(2, 4, 3);
	TestEqual(TEXT("initial iron total"), TotalOf(1001), 15);
	TestEqual(TEXT("initial stone total"), TotalOf(4), 3);

	TestEqual(TEXT("cross-slot removal returns the count"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById(nullptr, 1001, 4), 4);
	TestEqual(TEXT("cross-slot removal conserves the remainder"), TotalOf(1001), 11);

	TestEqual(TEXT("slot removal returns the count"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventorySlot(nullptr, 1, 1001, 3), 3);
	TestEqual(TEXT("slot removal conserves the remainder"), TotalOf(1001), 8);
	TestEqual(TEXT("untouched stone stays"), TotalOf(4), 3);

	// Split the six remaining in slot 0 into 3 + 3 in slot 3.
	FQuickSlotData Source = UQuickSlotsInventorySystem::GetQuickSlotData(0);
	const int32 Split = UQuickSlotsInventorySystem::GetStackSplitCount(Source.ItemCount);
	FQuickSlotData SplitPart;
	SplitPart.ItemID = Source.ItemID;
	SplitPart.ItemCount = Split;
	Source.ItemCount -= Split;
	UQuickSlotsInventorySystem::SetQuickSlotData(0, Source);
	UQuickSlotsInventorySystem::SetQuickSlotData(3, SplitPart);
	TestEqual(TEXT("split conserves the total"), TotalOf(1001), 8);
	TestEqual(TEXT("split slot holds half"),
		UQuickSlotsInventorySystem::GetQuickSlotData(3).ItemCount, Split);

	// Merge slot 3 (3) with slot 1 (2) into slot 4 (5).
	const int32 MergeA = UQuickSlotsInventorySystem::GetQuickSlotData(3).ItemCount;
	const int32 MergeB = UQuickSlotsInventorySystem::GetQuickSlotData(1).ItemCount;
	FQuickSlotData Merged;
	Merged.ItemID = 1001;
	Merged.ItemCount = MergeA + MergeB;
	UQuickSlotsInventorySystem::SetQuickSlotData(4, Merged);
	UQuickSlotsInventorySystem::SetQuickSlotData(3, FQuickSlotData());
	UQuickSlotsInventorySystem::SetQuickSlotData(1, FQuickSlotData());
	TestEqual(TEXT("merge conserves the total"), TotalOf(1001), 8);
	TestEqual(TEXT("merged slot holds the sum"),
		UQuickSlotsInventorySystem::GetQuickSlotData(4).ItemCount, 5);

	TestEqual(TEXT("removal never below zero"),
		UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById(nullptr, 1001, 999), 8);
	TestEqual(TEXT("empty inventory totals zero"), TotalOf(1001), 0);

	UQuickSlotsInventorySystem::ClearAllQuickSlots();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
