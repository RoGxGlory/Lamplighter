#include "World/WorldSaveSystem.h"

#include "Power/PowerRules.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"

namespace
{
	constexpr uint32 WorldSaveMagic = 0x504D414C; // 'LAMP'
	constexpr int64 MaxWorldSaveBytes = 16 * 1024 * 1024;
	constexpr float MaxSavedHealth = 100000.0f;
	constexpr float MaxSavedStamina = 100000.0f;
	constexpr float MaxSavedArmor = 100.0f;
	constexpr int32 MaxSavedXP = 100000000;
	constexpr int32 MaxSavedLevel = 100000;
	constexpr int32 MaxQuickSlotCount = 1000000;
	constexpr int32 MaxSavedPOIs = 4096;
	constexpr int32 MaxSavedPOIAnchors = 64;
	constexpr int32 MaxSavedLootedContainers = 256;

	bool WriteBoundedString(FArchive& Archive, const FString& Value)
	{
		FTCHARToUTF8 Utf8(*Value);
		int32 Length = FMath::Min(Utf8.Length(), LamplighterSave::MaxWorldNameBytes);
		Archive << Length;
		if (Length > 0)
		{
			Archive.Serialize(const_cast<ANSICHAR*>(Utf8.Get()), Length);
		}
		return true;
	}

	bool ReadBoundedString(FArchive& Reader, FString& OutValue)
	{
		int32 Length = 0;
		Reader << Length;
		if (Length < 0 || Length > LamplighterSave::MaxWorldNameBytes)
		{
			return false;
		}

		const int64 Remaining = Reader.TotalSize() - Reader.Tell();
		if (Remaining < Length)
		{
			return false;
		}

		TArray<ANSICHAR> Buffer;
		Buffer.SetNumUninitialized(Length + 1);
		if (Length > 0)
		{
			Reader.Serialize(Buffer.GetData(), Length);
		}
		Buffer[Length] = '\0';
		OutValue = FString(UTF8_TO_TCHAR(Buffer.GetData()));
		return true;
	}

	void Sanitize(FWorldSaveData& Data)
	{
		Data.WorldName = Data.WorldName.Left(128);
		Data.Health = FMath::Clamp(Data.Health, 0.0f, MaxSavedHealth);
		Data.Stamina = FMath::Clamp(Data.Stamina, 0.0f, MaxSavedStamina);
		Data.Armor = FMath::Clamp(Data.Armor, 0.0f, MaxSavedArmor);
		Data.CurrentXP = FMath::Clamp(Data.CurrentXP, 0, MaxSavedXP);
		Data.Level = FMath::Clamp(Data.Level, 0, MaxSavedLevel);
		Data.XPToNextLevel = FMath::Clamp(Data.XPToNextLevel, 1, MaxSavedXP);
		Data.TimeOfDay = FMath::Clamp(Data.TimeOfDay, 0.0f, 1.0f);
		Data.WeatherTransitionAlpha = FMath::Clamp(Data.WeatherTransitionAlpha, 0.0f, 1.0f);
		Data.WeatherTimeRemaining = FMath::Clamp(Data.WeatherTimeRemaining, 0.0f, 86400.0f);
		Data.QuickSlots.SetNum(FMath::Min(Data.QuickSlots.Num(), LamplighterSave::MaxSavedQuickSlots));
		for (FSavedQuickSlot& Slot : Data.QuickSlots)
		{
			Slot.ItemCount = FMath::Clamp(Slot.ItemCount, 0, MaxQuickSlotCount);
			Slot.MaxStackSize = FMath::Clamp(Slot.MaxStackSize, 1, MaxQuickSlotCount);
			if (Slot.ItemID <= 0 && Slot.BlockID != 0)
			{
				Slot.ItemID = Slot.BlockID;
			}
			if (Slot.ItemCount <= 0 || Slot.ItemID <= 0)
			{
				Slot.ItemID = 0;
				Slot.BlockID = 0;
				Slot.ItemCount = 0;
			}
		}

		Data.Batteries.SetNum(FMath::Min(Data.Batteries.Num(), LamplighterSave::MaxSavedBatteries));
		for (FSavedBattery& Battery : Data.Batteries)
		{
			Battery.Voxel.X = FMath::Clamp(Battery.Voxel.X, -1000000, 1000000);
			Battery.Voxel.Y = FMath::Clamp(Battery.Voxel.Y, -1000000, 1000000);
			Battery.Voxel.Z = FMath::Clamp(Battery.Voxel.Z, -1000000, 1000000);
			Battery.Charge = FMath::Clamp(
				Battery.Charge, 0.0f, LamplighterPower::BatteryCapacitySeconds);
		}

		auto SanitizeFurnaceState = [](FSavedItemFurnace& Furnace)
		{
			auto SanitizeStack = [](int32& ItemID, int32& Count)
			{
				Count = FMath::Clamp(Count, 0, LamplighterSave::MaxItemFurnaceCount);
				ItemID = FMath::Clamp(ItemID, 0, 1000000);
				if (Count <= 0 || ItemID <= 0)
				{
					ItemID = 0;
					Count = 0;
				}
			};
			SanitizeStack(Furnace.InputID, Furnace.InputCount);
			SanitizeStack(Furnace.FuelID, Furnace.FuelCount);
			SanitizeStack(Furnace.OutputID, Furnace.OutputCount);
			Furnace.BurnRemaining = FMath::Clamp(
				Furnace.BurnRemaining, 0.0f, LamplighterSave::MaxItemFurnaceTimer);
			Furnace.CookProgress = FMath::Clamp(
				Furnace.CookProgress, 0.0f, LamplighterSave::MaxItemFurnaceTimer);
		};
		SanitizeFurnaceState(Data.ItemFurnace);

		Data.Furnaces.SetNum(FMath::Min(Data.Furnaces.Num(), LamplighterSave::MaxSavedFurnaces));
		for (FSavedItemFurnaceRecord& Record : Data.Furnaces)
		{
			Record.Voxel.X = FMath::Clamp(Record.Voxel.X, -1000000, 1000000);
			Record.Voxel.Y = FMath::Clamp(Record.Voxel.Y, -1000000, 1000000);
			Record.Voxel.Z = FMath::Clamp(Record.Voxel.Z, 0, 4096);
			SanitizeFurnaceState(Record.State);
		}

		Data.POIs.SetNum(FMath::Min(Data.POIs.Num(), MaxSavedPOIs));
		for (FPOIInstance& POI : Data.POIs)
		{
			if (static_cast<uint8>(POI.Type) > static_cast<uint8>(EPOIType::Chapel))
			{
				POI.Type = EPOIType::None;
			}
			POI.PadOrigin.Z = FMath::Clamp(POI.PadOrigin.Z, 0, 4096);
			POI.AngelNestRemaining = FMath::Clamp(POI.AngelNestRemaining, 0, 1024);
			POI.AngelAnchors.SetNum(FMath::Min(POI.AngelAnchors.Num(), MaxSavedPOIAnchors));
			for (FIntVector& Anchor : POI.AngelAnchors)
			{
				Anchor.Z = FMath::Clamp(Anchor.Z, 0, 4096);
			}
			POI.LootedContainers.SetNum(FMath::Min(POI.LootedContainers.Num(), MaxSavedLootedContainers));
			POI.ContainerStates.SetNum(FMath::Min(
				POI.ContainerStates.Num(), LamplighterSave::MaxSavedContainerStates));
			for (FPOIContainerState& State : POI.ContainerStates)
			{
				State.Remaining.SetNum(FMath::Min(
					State.Remaining.Num(), LamplighterSave::MaxSavedContainerStacks));
				for (FPOIItemStack& Stack : State.Remaining)
				{
					Stack.Count = FMath::Clamp(Stack.Count, 0, MaxQuickSlotCount);
				}
				State.Remaining.RemoveAll([](const FPOIItemStack& Stack)
				{
					return Stack.BlockID == 0 || Stack.Count <= 0;
				});
			}
		}
	}
}

FString LamplighterSave::GetSaveRootDirectory()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"));
}

FString LamplighterSave::GetWorldSaveFilePath(const FString& WorldDirectory)
{
	return FPaths::Combine(WorldDirectory, TEXT("World.dat"));
}

bool LamplighterSave::HasWorldSave(const FString& WorldDirectory)
{
	return !WorldDirectory.IsEmpty()
		&& IFileManager::Get().FileExists(*GetWorldSaveFilePath(WorldDirectory));
}

bool LamplighterSave::SaveWorldState(
	const FString& WorldDirectory,
	const FWorldSaveData& Data,
	FString& OutError)
{
	OutError.Reset();

	if (WorldDirectory.IsEmpty())
	{
		OutError = TEXT("The world directory is empty.");
		return false;
	}

	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	if (!PlatformFile.CreateDirectoryTree(*WorldDirectory))
	{
		OutError = FString::Printf(TEXT("Could not create the save directory '%s'."), *WorldDirectory);
		return false;
	}

	FWorldSaveData Sanitized = Data;
	Sanitize(Sanitized);

	FBufferArchive Archive;
	uint32 Magic = WorldSaveMagic;
	int32 Version = WorldSaveVersion;
	Archive << Magic;
	Archive << Version;
	WriteBoundedString(Archive, Sanitized.WorldName);
	Archive << Sanitized.WorldSeed;

	uint8 bHasPlayerState = Sanitized.bHasPlayerState ? 1 : 0;
	Archive << bHasPlayerState;
	Archive << Sanitized.PlayerLocation;
	Archive << Sanitized.PlayerRotation;
	Archive << Sanitized.Health;
	Archive << Sanitized.Stamina;
	Archive << Sanitized.Armor;
	Archive << Sanitized.CurrentXP;
	Archive << Sanitized.Level;
	Archive << Sanitized.XPToNextLevel;
	Archive << Sanitized.ToolTier;

	Archive << Sanitized.TimeOfDay;
	Archive << Sanitized.DayCount;
	Archive << Sanitized.CurrentWeather;
	Archive << Sanitized.TargetWeather;
	Archive << Sanitized.WeatherTransitionAlpha;
	Archive << Sanitized.WeatherTimeRemaining;

	int32 SlotCount = Sanitized.QuickSlots.Num();
	Archive << SlotCount;
	for (const FSavedQuickSlot& Slot : Sanitized.QuickSlots)
	{
		int32 ItemID = Slot.ItemID > 0 ? Slot.ItemID : Slot.BlockID;
		int32 ItemCount = Slot.ItemCount;
		int32 MaxStackSize = Slot.MaxStackSize;
		Archive << ItemID;
		Archive << ItemCount;
		Archive << MaxStackSize;
	}

	int32 POICount = Sanitized.POIs.Num();
	Archive << POICount;
	for (const FPOIInstance& POI : Sanitized.POIs)
	{
		int32 RegionX = POI.RegionCoord.X;
		int32 RegionY = POI.RegionCoord.Y;
		uint8 Type = static_cast<uint8>(POI.Type);
		int32 PadX = POI.PadOrigin.X;
		int32 PadY = POI.PadOrigin.Y;
		int32 PadZ = POI.PadOrigin.Z;
		Archive << RegionX;
		Archive << RegionY;
		Archive << Type;
		Archive << PadX;
		Archive << PadY;
		Archive << PadZ;
		WriteBoundedString(Archive, POI.NestId.ToString());

		int32 NestRemaining = POI.AngelNestRemaining;
		uint8 Flags = (POI.bNestSpawned ? 1 : 0)
			| (POI.bNestCleared ? 2 : 0)
			| (POI.bDiscovered ? 4 : 0)
			| (POI.bVillageLit ? 8 : 0);
		Archive << NestRemaining;
		Archive << Flags;

		int32 AnchorCount = POI.AngelAnchors.Num();
		Archive << AnchorCount;
		for (const FIntVector& Anchor : POI.AngelAnchors)
		{
			int32 X = Anchor.X;
			int32 Y = Anchor.Y;
			int32 Z = Anchor.Z;
			Archive << X;
			Archive << Y;
			Archive << Z;
		}

		int32 LootCount = POI.LootedContainers.Num();
		Archive << LootCount;
		for (const FName& Looted : POI.LootedContainers)
		{
			WriteBoundedString(Archive, Looted.ToString());
		}

		int32 ContainerStateCount = POI.ContainerStates.Num();
		Archive << ContainerStateCount;
		for (const FPOIContainerState& State : POI.ContainerStates)
		{
			WriteBoundedString(Archive, State.Id.ToString());
			int32 StackCount = State.Remaining.Num();
			Archive << StackCount;
			for (const FPOIItemStack& Stack : State.Remaining)
			{
				uint8 BlockID = Stack.BlockID;
				int32 Count = Stack.Count;
				Archive << BlockID;
				Archive << Count;
			}
		}
	}

	int32 BatteryCount = Sanitized.Batteries.Num();
	Archive << BatteryCount;
	for (const FSavedBattery& Battery : Sanitized.Batteries)
	{
		int32 X = Battery.Voxel.X;
		int32 Y = Battery.Voxel.Y;
		int32 Z = Battery.Voxel.Z;
		float Charge = Battery.Charge;
		Archive << X;
		Archive << Y;
		Archive << Z;
		Archive << Charge;
	}

	const FSavedItemFurnace& Furnace = Sanitized.ItemFurnace;
	int32 FurnaceInputID = Furnace.InputID;
	int32 FurnaceInputCount = Furnace.InputCount;
	int32 FurnaceFuelID = Furnace.FuelID;
	int32 FurnaceFuelCount = Furnace.FuelCount;
	int32 FurnaceOutputID = Furnace.OutputID;
	int32 FurnaceOutputCount = Furnace.OutputCount;
	float FurnaceBurnRemaining = Furnace.BurnRemaining;
	float FurnaceCookProgress = Furnace.CookProgress;
	Archive << FurnaceInputID;
	Archive << FurnaceInputCount;
	Archive << FurnaceFuelID;
	Archive << FurnaceFuelCount;
	Archive << FurnaceOutputID;
	Archive << FurnaceOutputCount;
	Archive << FurnaceBurnRemaining;
	Archive << FurnaceCookProgress;

	int32 FurnaceCount = Sanitized.Furnaces.Num();
	Archive << FurnaceCount;
	for (const FSavedItemFurnaceRecord& Record : Sanitized.Furnaces)
	{
		int32 X = Record.Voxel.X;
		int32 Y = Record.Voxel.Y;
		int32 Z = Record.Voxel.Z;
		int32 InputID = Record.State.InputID;
		int32 InputCount = Record.State.InputCount;
		int32 FuelID = Record.State.FuelID;
		int32 FuelCount = Record.State.FuelCount;
		int32 OutputID = Record.State.OutputID;
		int32 OutputCount = Record.State.OutputCount;
		float BurnRemaining = Record.State.BurnRemaining;
		float CookProgress = Record.State.CookProgress;
		Archive << X;
		Archive << Y;
		Archive << Z;
		Archive << InputID;
		Archive << InputCount;
		Archive << FuelID;
		Archive << FuelCount;
		Archive << OutputID;
		Archive << OutputCount;
		Archive << BurnRemaining;
		Archive << CookProgress;
	}

	const FString FinalPath = GetWorldSaveFilePath(WorldDirectory);
	const FString TempPath = FinalPath + TEXT(".tmp");

	if (!FFileHelper::SaveArrayToFile(Archive, *TempPath))
	{
		OutError = FString::Printf(TEXT("Could not write the temporary save '%s'."), *TempPath);
		return false;
	}

	if (!IFileManager::Get().Move(*FinalPath, *TempPath, true, true))
	{
		IFileManager::Get().Delete(*TempPath, false, true, true);
		OutError = FString::Printf(TEXT("Could not replace the save '%s'."), *FinalPath);
		return false;
	}

	return true;
}

bool LamplighterSave::LoadWorldState(
	const FString& WorldDirectory,
	FWorldSaveData& OutData,
	FString& OutError)
{
	OutError.Reset();

	if (WorldDirectory.IsEmpty())
	{
		OutError = TEXT("The world directory is empty.");
		return false;
	}

	const FString FilePath = GetWorldSaveFilePath(WorldDirectory);
	TArray<uint8> FileBytes;
	if (!FFileHelper::LoadFileToArray(FileBytes, *FilePath))
	{
		OutError = FString::Printf(TEXT("No readable world save at '%s'."), *FilePath);
		return false;
	}

	if (FileBytes.Num() < 16 || FileBytes.Num() > MaxWorldSaveBytes)
	{
		OutError = TEXT("The world save has an invalid size.");
		return false;
	}

	FMemoryReader Reader(FileBytes);
	uint32 Magic = 0;
	int32 Version = 0;
	Reader << Magic;
	Reader << Version;

	if (Magic != WorldSaveMagic)
	{
		OutError = TEXT("The world save has a bad magic number.");
		return false;
	}

	if (Version < MinWorldSaveVersion || Version > WorldSaveVersion)
	{
		OutError = FString::Printf(
			TEXT("Unsupported world save version %d (supported %d..%d)."),
			Version,
			MinWorldSaveVersion,
			WorldSaveVersion);
		return false;
	}

	FWorldSaveData Data;
	if (!ReadBoundedString(Reader, Data.WorldName))
	{
		OutError = TEXT("The world name is corrupted.");
		return false;
	}

	Reader << Data.WorldSeed;

	uint8 bHasPlayerState = 0;
	Reader << bHasPlayerState;
	Data.bHasPlayerState = bHasPlayerState != 0;
	Reader << Data.PlayerLocation;
	Reader << Data.PlayerRotation;
	Reader << Data.Health;
	Reader << Data.Stamina;
	Reader << Data.Armor;
	Reader << Data.CurrentXP;
	Reader << Data.Level;
	Reader << Data.XPToNextLevel;
	Reader << Data.ToolTier;

	Reader << Data.TimeOfDay;
	Reader << Data.DayCount;
	Reader << Data.CurrentWeather;
	Reader << Data.TargetWeather;
	Reader << Data.WeatherTransitionAlpha;
	Reader << Data.WeatherTimeRemaining;

	int32 SlotCount = 0;
	Reader << SlotCount;
	if (SlotCount < 0 || SlotCount > MaxSavedQuickSlots)
	{
		OutError = TEXT("The quick-slot count is out of range.");
		return false;
	}

	// Three fields per slot: reject a count that cannot fit in the remaining file before
	// allocating anything. v2 slots are 9 bytes (uint8 id), v3 slots are 12 (int32 id).
	const int64 Remaining = Reader.TotalSize() - Reader.Tell();
	const int64 SlotBytes = Version >= 3 ? (4 + 4 + 4) : (1 + 4 + 4);
	if (Remaining < static_cast<int64>(SlotCount) * SlotBytes)
	{
		OutError = TEXT("The quick-slot table is truncated.");
		return false;
	}

	Data.QuickSlots.SetNum(SlotCount);
	for (FSavedQuickSlot& Slot : Data.QuickSlots)
	{
		if (Version >= 3)
		{
			Reader << Slot.ItemID;
			Slot.BlockID = Slot.ItemID > 0 && Slot.ItemID <= 255
				? static_cast<uint8>(Slot.ItemID)
				: 0;
		}
		else
		{
			Reader << Slot.BlockID;
			Slot.ItemID = Slot.BlockID;
		}
		Reader << Slot.ItemCount;
		Reader << Slot.MaxStackSize;
	}

	if (Version >= 2)
	{
		int32 POICount = 0;
		Reader << POICount;
		if (POICount < 0 || POICount > MaxSavedPOIs)
		{
			OutError = TEXT("The POI count is out of range.");
			return false;
		}

		Data.POIs.SetNum(POICount);
		for (FPOIInstance& POI : Data.POIs)
		{
			int32 RegionX = 0;
			int32 RegionY = 0;
			uint8 Type = 0;
			int32 PadX = 0;
			int32 PadY = 0;
			int32 PadZ = 0;
			Reader << RegionX;
			Reader << RegionY;
			Reader << Type;
			Reader << PadX;
			Reader << PadY;
			Reader << PadZ;

			FString NestId;
			if (!ReadBoundedString(Reader, NestId))
			{
				OutError = TEXT("The POI nest id is corrupted.");
				return false;
			}

			int32 NestRemaining = 0;
			uint8 Flags = 0;
			Reader << NestRemaining;
			Reader << Flags;

			int32 AnchorCount = 0;
			Reader << AnchorCount;
			if (AnchorCount < 0 || AnchorCount > MaxSavedPOIAnchors)
			{
				OutError = TEXT("The POI anchor count is out of range.");
				return false;
			}

			TArray<FIntVector> Anchors;
			Anchors.SetNum(AnchorCount);
			for (FIntVector& Anchor : Anchors)
			{
				int32 X = 0;
				int32 Y = 0;
				int32 Z = 0;
				Reader << X;
				Reader << Y;
				Reader << Z;
				Anchor = FIntVector(X, Y, Z);
			}

			int32 LootCount = 0;
			Reader << LootCount;
			if (LootCount < 0 || LootCount > MaxSavedLootedContainers)
			{
				OutError = TEXT("The POI loot count is out of range.");
				return false;
			}

			TArray<FName> Looted;
			Looted.Reserve(LootCount);
			for (int32 Index = 0; Index < LootCount; ++Index)
			{
				FString ContainerId;
				if (!ReadBoundedString(Reader, ContainerId))
				{
					OutError = TEXT("The POI loot id is corrupted.");
					return false;
				}
				Looted.Add(FName(*ContainerId));
			}

			if (Version >= 5)
			{
				int32 ContainerStateCount = 0;
				Reader << ContainerStateCount;
				if (ContainerStateCount < 0 || ContainerStateCount > MaxSavedContainerStates)
				{
					OutError = TEXT("The POI container-state count is out of range.");
					return false;
				}
				POI.ContainerStates.SetNum(ContainerStateCount);
				for (FPOIContainerState& State : POI.ContainerStates)
				{
					FString StateId;
					if (!ReadBoundedString(Reader, StateId))
					{
						OutError = TEXT("The POI container-state id is corrupted.");
						return false;
					}
					State.Id = FName(*StateId);

					int32 StackCount = 0;
					Reader << StackCount;
					if (StackCount < 0 || StackCount > MaxSavedContainerStacks)
					{
						OutError = TEXT("The POI container stack count is out of range.");
						return false;
					}
					State.Remaining.SetNum(StackCount);
					for (FPOIItemStack& Stack : State.Remaining)
					{
						uint8 BlockID = 0;
						int32 Count = 0;
						Reader << BlockID;
						Reader << Count;
						Stack.BlockID = BlockID;
						Stack.Count = Count;
					}
				}
			}

			POI.RegionCoord = FIntPoint(RegionX, RegionY);
			POI.Type = static_cast<EPOIType>(FMath::Clamp<int32>(Type, 0, static_cast<int32>(EPOIType::Chapel)));
			POI.PadOrigin = FIntVector(PadX, PadY, PadZ);
			POI.NestId = FName(*NestId);
			POI.AngelNestRemaining = NestRemaining;
			POI.bNestSpawned = (Flags & 1) != 0;
			POI.bNestCleared = (Flags & 2) != 0;
			POI.bDiscovered = (Flags & 4) != 0;
			POI.bVillageLit = (Flags & 8) != 0;
			POI.AngelAnchors = MoveTemp(Anchors);
			POI.LootedContainers = MoveTemp(Looted);
		}
	}

	if (Version >= 4)
	{
		int32 BatteryCount = 0;
		Reader << BatteryCount;
		if (BatteryCount < 0 || BatteryCount > MaxSavedBatteries)
		{
			OutError = TEXT("The battery count is out of range.");
			return false;
		}

		const int64 RemainingBatteryBytes = Reader.TotalSize() - Reader.Tell();
		if (RemainingBatteryBytes < static_cast<int64>(BatteryCount) * (4 + 4 + 4 + 4))
		{
			OutError = TEXT("The battery table is truncated.");
			return false;
		}

		Data.Batteries.SetNum(BatteryCount);
		for (FSavedBattery& Battery : Data.Batteries)
		{
			int32 X = 0;
			int32 Y = 0;
			int32 Z = 0;
			float Charge = 0.0f;
			Reader << X;
			Reader << Y;
			Reader << Z;
			Reader << Charge;
			Battery.Voxel = FIntVector(X, Y, Z);
			Battery.Charge = Charge;
		}
	}

	if (Version >= 6)
	{
		FSavedItemFurnace Furnace;
		Reader << Furnace.InputID;
		Reader << Furnace.InputCount;
		Reader << Furnace.FuelID;
		Reader << Furnace.FuelCount;
		Reader << Furnace.OutputID;
		Reader << Furnace.OutputCount;
		Reader << Furnace.BurnRemaining;
		Reader << Furnace.CookProgress;
		Data.ItemFurnace = Furnace;
	}

	if (Version >= 7)
	{
		int32 FurnaceCount = 0;
		Reader << FurnaceCount;
		if (FurnaceCount < 0 || FurnaceCount > MaxSavedFurnaces)
		{
			OutError = TEXT("The per-voxel furnace count is out of range.");
			return false;
		}
		Data.Furnaces.SetNum(FurnaceCount);
		for (FSavedItemFurnaceRecord& Record : Data.Furnaces)
		{
			int32 X = 0;
			int32 Y = 0;
			int32 Z = 0;
			Reader << X;
			Reader << Y;
			Reader << Z;
			Record.Voxel = FIntVector(X, Y, Z);
			Reader << Record.State.InputID;
			Reader << Record.State.InputCount;
			Reader << Record.State.FuelID;
			Reader << Record.State.FuelCount;
			Reader << Record.State.OutputID;
			Reader << Record.State.OutputCount;
			Reader << Record.State.BurnRemaining;
			Reader << Record.State.CookProgress;
		}
	}

	if (Reader.IsError())
	{
		OutError = TEXT("The world save could not be decoded.");
		return false;
	}

	Sanitize(Data);
	OutData = MoveTemp(Data);
	return true;
}

bool LamplighterSave::ReadWorldSummary(
	const FString& WorldDirectory,
	FString& OutWorldName,
	int32& OutSeed)
{
	FWorldSaveData Data;
	FString Error;
	if (!LoadWorldState(WorldDirectory, Data, Error))
	{
		return false;
	}

	OutWorldName = Data.WorldName;
	OutSeed = Data.WorldSeed;
	return true;
}

FString LamplighterSave::FindLatestWorldDirectory(const FString& SaveRoot)
{
	const FString Root = SaveRoot.IsEmpty() ? GetSaveRootDirectory() : SaveRoot;
	TArray<FString> Entries;
	IFileManager::Get().FindFiles(Entries, *(Root / TEXT("World_*")), false, true);

	FString BestDirectory;
	FDateTime BestTimestamp = FDateTime::MinValue();

	for (const FString& Entry : Entries)
	{
		const FString Directory = FPaths::Combine(Root, Entry);
		if (!IFileManager::Get().DirectoryExists(*Directory))
		{
			continue;
		}

		const FString WorldFile = GetWorldSaveFilePath(Directory);
		const bool bHasState = IFileManager::Get().FileExists(*WorldFile);
		const bool bHasEntities = IFileManager::Get().FileExists(*FPaths::Combine(Directory, TEXT("Entities.dat")));

		bool bHasChunks = false;
		TArray<FString> ChunkFiles;
		IFileManager::Get().FindFiles(ChunkFiles, *(Directory / TEXT("Chunk_*.dat")), true, false);
		bHasChunks = ChunkFiles.Num() > 0;

		if (!bHasState && !bHasEntities && !bHasChunks)
		{
			continue;
		}

		const FDateTime Timestamp = bHasState
			? IFileManager::Get().GetTimeStamp(*WorldFile)
			: FDateTime::MinValue();

		const FDateTime EffectiveTimestamp = Timestamp > FDateTime::MinValue()
			? Timestamp
			: IFileManager::Get().GetTimeStamp(*Directory);

		if (BestDirectory.IsEmpty() || EffectiveTimestamp > BestTimestamp)
		{
			BestDirectory = Directory;
			BestTimestamp = EffectiveTimestamp;
		}
	}

	return BestDirectory;
}
