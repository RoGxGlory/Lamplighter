#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "World/WorldSaveSystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	FString MakeAutomationSaveDirectory(const TCHAR* Name)
	{
		return FPaths::Combine(
			FPaths::ProjectSavedDir(),
			TEXT("SaveGames"),
			TEXT("Automation"),
			FString::Printf(TEXT("%s_%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits)));
	}

	FWorldSaveData MakeSampleSaveData()
	{
		FWorldSaveData Data;
		Data.WorldName = TEXT("La maison de verre");
		Data.WorldSeed = 424242;
		Data.bHasPlayerState = true;
		Data.PlayerLocation = FVector(1234.5, -987.25, 640.0);
		Data.PlayerRotation = FRotator(12.5, 91.0, 0.0);
		Data.Health = 14.5f;
		Data.Stamina = 33.25f;
		Data.Armor = 5.0f;
		Data.CurrentXP = 12;
		Data.Level = 3;
		Data.XPToNextLevel = 16;
		Data.ToolTier = 3;
		Data.TimeOfDay = 0.75f;
		Data.DayCount = 4;
		Data.CurrentWeather = 2;
		Data.TargetWeather = 3;
		Data.WeatherTransitionAlpha = 0.5f;
		Data.WeatherTimeRemaining = 42.5f;

		for (int32 Index = 0; Index < 9; ++Index)
		{
			FSavedQuickSlot Slot;
			Slot.ItemID = Index + 1;
			Slot.BlockID = static_cast<uint8>(Index + 1);
			Slot.ItemCount = (Index + 1) * 3;
			Slot.MaxStackSize = 64;
			Data.QuickSlots.Add(Slot);
		}

		FSavedBattery BatteryA;
		BatteryA.Voxel = FIntVector(-120, 340, 77);
		BatteryA.Charge = 412.5f;
		Data.Batteries.Add(BatteryA);

		FSavedBattery BatteryB;
		BatteryB.Voxel = FIntVector(1210, -40, 65);
		BatteryB.Charge = 0.0f;
		Data.Batteries.Add(BatteryB);

		Data.ItemFurnace.InputID = 7;
		Data.ItemFurnace.InputCount = 5;
		Data.ItemFurnace.FuelID = 1005;
		Data.ItemFurnace.FuelCount = 3;
		Data.ItemFurnace.OutputID = 1001;
		Data.ItemFurnace.OutputCount = 2;
		Data.ItemFurnace.BurnRemaining = 42.5f;
		Data.ItemFurnace.CookProgress = 3.25f;

		FSavedItemFurnaceRecord FurnaceRecord;
		FurnaceRecord.Voxel = FIntVector(1200, -1900, 78);
		FurnaceRecord.State.InputID = 7;
		FurnaceRecord.State.InputCount = 4;
		FurnaceRecord.State.FuelID = 1005;
		FurnaceRecord.State.FuelCount = 2;
		FurnaceRecord.State.OutputID = 1001;
		FurnaceRecord.State.OutputCount = 1;
		FurnaceRecord.State.BurnRemaining = 30.5f;
		FurnaceRecord.State.CookProgress = 2.25f;
		Data.Furnaces.Add(FurnaceRecord);

		FPOIInstance POI;
		POI.RegionCoord = FIntPoint(1, -2);
		POI.Type = EPOIType::Chapel;
		POI.PadOrigin = FIntVector(1200, -1900, 78);
		POI.NestId = FName(TEXT("POI_1_-2"));
		POI.AngelNestRemaining = 1;
		POI.bNestSpawned = true;
		POI.bNestCleared = false;
		POI.bDiscovered = true;
		POI.bVillageLit = false;
		POI.AngelAnchors.Add(FIntVector(1220, -1878, 73));
		POI.AngelAnchors.Add(FIntVector(1210, -1888, 73));
		POI.LootedContainers.Add(FName(TEXT("Reliquary")));

		FPOIContainerState PartialContainer;
		PartialContainer.Id = FName(TEXT("CandleCache"));
		FPOIItemStack Torches;
		Torches.BlockID = static_cast<uint8>(EBlockType::Torch);
		Torches.Count = 6;
		PartialContainer.Remaining.Add(Torches);
		POI.ContainerStates.Add(PartialContainer);

		Data.POIs.Add(POI);

		return Data;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FWorldSaveRoundTripTest,
	"Lamplighter.Save.WorldStateRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldSaveRoundTripTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeAutomationSaveDirectory(TEXT("RoundTrip"));
	const FWorldSaveData Expected = MakeSampleSaveData();

	FString Error;
	TestTrue(TEXT("World state saves"), LamplighterSave::SaveWorldState(Directory, Expected, Error));
	TestTrue(TEXT("World.dat exists"), LamplighterSave::HasWorldSave(Directory));

	FWorldSaveData Loaded;
	TestTrue(TEXT("World state loads"), LamplighterSave::LoadWorldState(Directory, Loaded, Error));

	TestEqual(TEXT("World name"), Loaded.WorldName, Expected.WorldName);
	TestEqual(TEXT("World seed"), Loaded.WorldSeed, Expected.WorldSeed);
	TestTrue(TEXT("Player flag"), Loaded.bHasPlayerState);
	TestTrue(TEXT("Player location X"), FMath::IsNearlyEqual(Loaded.PlayerLocation.X, Expected.PlayerLocation.X, 0.01));
	TestTrue(TEXT("Player location Y"), FMath::IsNearlyEqual(Loaded.PlayerLocation.Y, Expected.PlayerLocation.Y, 0.01));
	TestTrue(TEXT("Player location Z"), FMath::IsNearlyEqual(Loaded.PlayerLocation.Z, Expected.PlayerLocation.Z, 0.01));
	TestTrue(TEXT("Player yaw"), FMath::IsNearlyEqual(Loaded.PlayerRotation.Yaw, Expected.PlayerRotation.Yaw, 0.01));
	TestTrue(TEXT("Health"), FMath::IsNearlyEqual(Loaded.Health, Expected.Health, 0.001f));
	TestTrue(TEXT("Stamina"), FMath::IsNearlyEqual(Loaded.Stamina, Expected.Stamina, 0.001f));
	TestTrue(TEXT("Armor"), FMath::IsNearlyEqual(Loaded.Armor, Expected.Armor, 0.001f));
	TestEqual(TEXT("XP"), Loaded.CurrentXP, Expected.CurrentXP);
	TestEqual(TEXT("Level"), Loaded.Level, Expected.Level);
	TestEqual(TEXT("XP to next"), Loaded.XPToNextLevel, Expected.XPToNextLevel);
	TestEqual(TEXT("Tool tier"), static_cast<int32>(Loaded.ToolTier), static_cast<int32>(Expected.ToolTier));
	TestTrue(TEXT("Time of day"), FMath::IsNearlyEqual(Loaded.TimeOfDay, Expected.TimeOfDay, 0.001f));
	TestEqual(TEXT("Day count"), Loaded.DayCount, Expected.DayCount);
	TestEqual(TEXT("Current weather"), Loaded.CurrentWeather, Expected.CurrentWeather);
	TestEqual(TEXT("Target weather"), Loaded.TargetWeather, Expected.TargetWeather);
	TestTrue(TEXT("Weather alpha"), FMath::IsNearlyEqual(Loaded.WeatherTransitionAlpha, Expected.WeatherTransitionAlpha, 0.001f));
	TestTrue(TEXT("Weather remaining"), FMath::IsNearlyEqual(Loaded.WeatherTimeRemaining, Expected.WeatherTimeRemaining, 0.001f));
	TestEqual(TEXT("Quick-slot count"), Loaded.QuickSlots.Num(), Expected.QuickSlots.Num());
	if (Loaded.QuickSlots.Num() == Expected.QuickSlots.Num())
	{
		for (int32 Index = 0; Index < Expected.QuickSlots.Num(); ++Index)
		{
			TestEqual(
				FString::Printf(TEXT("Slot %d item id"), Index),
				Loaded.QuickSlots[Index].ItemID,
				Expected.QuickSlots[Index].ItemID);
			TestEqual(
				FString::Printf(TEXT("Slot %d block id"), Index),
				static_cast<int32>(Loaded.QuickSlots[Index].BlockID),
				static_cast<int32>(Expected.QuickSlots[Index].BlockID));
			TestEqual(
				FString::Printf(TEXT("Slot %d count"), Index),
				Loaded.QuickSlots[Index].ItemCount,
				Expected.QuickSlots[Index].ItemCount);
		}
	}

	FString SummaryName;
	int32 SummarySeed = 0;
	TestTrue(TEXT("Summary reads"), LamplighterSave::ReadWorldSummary(Directory, SummaryName, SummarySeed));
	TestEqual(TEXT("Summary name"), SummaryName, Expected.WorldName);
	TestEqual(TEXT("Summary seed"), SummarySeed, Expected.WorldSeed);

	TestEqual(TEXT("Battery count"), Loaded.Batteries.Num(), Expected.Batteries.Num());
	if (Loaded.Batteries.Num() == Expected.Batteries.Num())
	{
		for (int32 Index = 0; Index < Expected.Batteries.Num(); ++Index)
		{
			TestTrue(TEXT("Battery voxel round-trips"),
				Loaded.Batteries[Index].Voxel == Expected.Batteries[Index].Voxel);
			TestTrue(TEXT("Battery charge round-trips"),
				FMath::IsNearlyEqual(Loaded.Batteries[Index].Charge,
					Expected.Batteries[Index].Charge, 0.01f));
		}
	}

	TestEqual(TEXT("Furnace input id"), Loaded.ItemFurnace.InputID, Expected.ItemFurnace.InputID);
	TestEqual(TEXT("Furnace input count"), Loaded.ItemFurnace.InputCount, Expected.ItemFurnace.InputCount);
	TestEqual(TEXT("Furnace fuel id"), Loaded.ItemFurnace.FuelID, Expected.ItemFurnace.FuelID);
	TestEqual(TEXT("Furnace fuel count"), Loaded.ItemFurnace.FuelCount, Expected.ItemFurnace.FuelCount);
	TestEqual(TEXT("Furnace output id"), Loaded.ItemFurnace.OutputID, Expected.ItemFurnace.OutputID);
	TestEqual(TEXT("Furnace output count"), Loaded.ItemFurnace.OutputCount, Expected.ItemFurnace.OutputCount);
	TestTrue(TEXT("Furnace burn round-trips"),
		FMath::IsNearlyEqual(Loaded.ItemFurnace.BurnRemaining, Expected.ItemFurnace.BurnRemaining, 0.01f));
	TestTrue(TEXT("Furnace cook round-trips"),
		FMath::IsNearlyEqual(Loaded.ItemFurnace.CookProgress, Expected.ItemFurnace.CookProgress, 0.01f));

	TestEqual(TEXT("Per-voxel furnace count"), Loaded.Furnaces.Num(), Expected.Furnaces.Num());
	if (Loaded.Furnaces.Num() == Expected.Furnaces.Num() && Loaded.Furnaces.Num() > 0)
	{
		const FSavedItemFurnaceRecord& LoadedRecord = Loaded.Furnaces[0];
		const FSavedItemFurnaceRecord& ExpectedRecord = Expected.Furnaces[0];
		TestTrue(TEXT("Per-voxel furnace voxel"), LoadedRecord.Voxel == ExpectedRecord.Voxel);
		TestEqual(TEXT("Per-voxel furnace input"), LoadedRecord.State.InputID, ExpectedRecord.State.InputID);
		TestEqual(TEXT("Per-voxel furnace input count"), LoadedRecord.State.InputCount, ExpectedRecord.State.InputCount);
		TestEqual(TEXT("Per-voxel furnace fuel"), LoadedRecord.State.FuelID, ExpectedRecord.State.FuelID);
		TestEqual(TEXT("Per-voxel furnace fuel count"), LoadedRecord.State.FuelCount, ExpectedRecord.State.FuelCount);
		TestEqual(TEXT("Per-voxel furnace output"), LoadedRecord.State.OutputID, ExpectedRecord.State.OutputID);
		TestEqual(TEXT("Per-voxel furnace output count"), LoadedRecord.State.OutputCount, ExpectedRecord.State.OutputCount);
		TestTrue(TEXT("Per-voxel furnace burn"),
			FMath::IsNearlyEqual(LoadedRecord.State.BurnRemaining, ExpectedRecord.State.BurnRemaining, 0.01f));
		TestTrue(TEXT("Per-voxel furnace cook"),
			FMath::IsNearlyEqual(LoadedRecord.State.CookProgress, ExpectedRecord.State.CookProgress, 0.01f));
	}

	TestEqual(TEXT("POI count"), Loaded.POIs.Num(), Expected.POIs.Num());
	if (Loaded.POIs.Num() == Expected.POIs.Num() && Loaded.POIs.Num() > 0)
	{
		const FPOIInstance& P = Loaded.POIs[0];
		TestTrue(TEXT("POI region"), P.RegionCoord == FIntPoint(1, -2));
		TestEqual(TEXT("POI type"), static_cast<int32>(P.Type), static_cast<int32>(EPOIType::Chapel));
		TestTrue(TEXT("POI pad origin"), P.PadOrigin == FIntVector(1200, -1900, 78));
		TestEqual(TEXT("POI nest id"), P.NestId, FName(TEXT("POI_1_-2")));
		TestEqual(TEXT("POI nest remaining"), P.AngelNestRemaining, 1);
		TestTrue(TEXT("POI nest spawned"), P.bNestSpawned);
		TestFalse(TEXT("POI nest not cleared"), P.bNestCleared);
		TestTrue(TEXT("POI discovered"), P.bDiscovered);
		TestEqual(TEXT("POI anchors"), P.AngelAnchors.Num(), 2);
		TestEqual(TEXT("POI loot count"), P.LootedContainers.Num(), 1);
		if (P.LootedContainers.Num() == 1)
		{
			TestEqual(TEXT("POI loot id"), P.LootedContainers[0], FName(TEXT("Reliquary")));
		}
		TestEqual(TEXT("POI container state count"), P.ContainerStates.Num(), 1);
		if (P.ContainerStates.Num() == 1)
		{
			const FPOIContainerState& State = P.ContainerStates[0];
			TestEqual(TEXT("POI container state id"), State.Id, FName(TEXT("CandleCache")));
			TestEqual(TEXT("POI container stack count"), State.Remaining.Num(), 1);
			if (State.Remaining.Num() == 1)
			{
				TestEqual(TEXT("POI container stack block"),
					static_cast<int32>(State.Remaining[0].BlockID),
					static_cast<int32>(EBlockType::Torch));
				TestEqual(TEXT("POI container stack count"), State.Remaining[0].Count, 6);
			}
		}
	}

	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FWorldSaveQuickSlotItemIDTest,
	"Lamplighter.Save.QuickSlotItemID",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldSaveQuickSlotItemIDTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeAutomationSaveDirectory(TEXT("QuickSlotItemID"));
	FWorldSaveData Expected;
	Expected.WorldSeed = 7;
	FSavedQuickSlot Ingots;
	Ingots.ItemID = 1001;
	Ingots.BlockID = 0;
	Ingots.ItemCount = 5;
	Ingots.MaxStackSize = 64;
	Expected.QuickSlots.Add(Ingots);

	FString Error;
	TestTrue(TEXT("save with a non-block item writes"),
		LamplighterSave::SaveWorldState(Directory, Expected, Error));

	FWorldSaveData Loaded;
	TestTrue(TEXT("save with a non-block item loads"),
		LamplighterSave::LoadWorldState(Directory, Loaded, Error));
	if (Loaded.QuickSlots.Num() == 1)
	{
		TestEqual(TEXT("non-block item id round-trips"), Loaded.QuickSlots[0].ItemID, 1001);
		TestEqual(TEXT("non-block item has no block mirror"),
			static_cast<int32>(Loaded.QuickSlots[0].BlockID), 0);
		TestEqual(TEXT("non-block item count round-trips"), Loaded.QuickSlots[0].ItemCount, 5);
	}

	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FWorldSaveCorruptionTest,
	"Lamplighter.Save.CorruptFileFallsBack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldSaveCorruptionTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeAutomationSaveDirectory(TEXT("Corrupt"));
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	PlatformFile.CreateDirectoryTree(*Directory);

	const FString FilePath = LamplighterSave::GetWorldSaveFilePath(Directory);
	TArray<uint8> Garbage;
	Garbage.Append({ 0x01, 0x02, 0x03, 0x04, 0x05 });
	TestTrue(TEXT("Garbage file writes"), FFileHelper::SaveArrayToFile(Garbage, *FilePath));
	TestTrue(TEXT("Garbage file is reported as present"), LamplighterSave::HasWorldSave(Directory));

	FWorldSaveData Loaded;
	Loaded.WorldName = TEXT("Sentinel");
	Loaded.WorldSeed = 999;
	FString Error;
	TestFalse(TEXT("Corrupted save is rejected"), LamplighterSave::LoadWorldState(Directory, Loaded, Error));
	TestEqual(TEXT("Rejected load leaves the output untouched"), Loaded.WorldName, FString(TEXT("Sentinel")));
	TestFalse(TEXT("Error explains the failure"), Error.IsEmpty());

	// A valid save replaces the corrupt one atomically and becomes readable again.
	const FWorldSaveData Expected = MakeSampleSaveData();
	TestTrue(TEXT("Valid save overwrites corruption"), LamplighterSave::SaveWorldState(Directory, Expected, Error));
	TestTrue(TEXT("Replacement save loads"), LamplighterSave::LoadWorldState(Directory, Loaded, Error));
	TestEqual(TEXT("Replacement seed"), Loaded.WorldSeed, Expected.WorldSeed);

	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FWorldSaveLatestDirectoryTest,
	"Lamplighter.Save.LatestWorldSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldSaveLatestDirectoryTest::RunTest(const FString& Parameters)
{
	const FString Root = MakeAutomationSaveDirectory(TEXT("Root"));
	FPlatformFileManager::Get().GetPlatformFile().CreateDirectoryTree(*Root);

	const FString Older = FPaths::Combine(Root, TEXT("World_101"));
	const FString Newer = FPaths::Combine(Root, TEXT("World_202"));

	FWorldSaveData OlderData = MakeSampleSaveData();
	OlderData.WorldName = TEXT("Ancien monde");
	OlderData.WorldSeed = 101;
	OlderData.QuickSlots.Empty();

	FWorldSaveData NewerData = MakeSampleSaveData();
	NewerData.WorldName = TEXT("Nouveau monde");
	NewerData.WorldSeed = 202;

	FString Error;
	TestTrue(TEXT("Older save writes"), LamplighterSave::SaveWorldState(Older, OlderData, Error));
	TestTrue(TEXT("Newer save writes"), LamplighterSave::SaveWorldState(Newer, NewerData, Error));

	// The test cannot sleep; force a distinct timestamp deterministically.
	const FDateTime OlderTime(2020, 1, 1);
	const FDateTime NewerTime(2021, 1, 1);
	IFileManager::Get().SetTimeStamp(*LamplighterSave::GetWorldSaveFilePath(Older), OlderTime);
	IFileManager::Get().SetTimeStamp(*LamplighterSave::GetWorldSaveFilePath(Newer), NewerTime);

	TestEqual(
		TEXT("Newest world is selected"),
		LamplighterSave::FindLatestWorldDirectory(Root),
		Newer);

	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
