#include "World/WorldSaveSystem.h"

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
			if (Slot.ItemCount <= 0)
			{
				Slot.BlockID = 0;
				Slot.ItemCount = 0;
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
		uint8 BlockID = Slot.BlockID;
		int32 ItemCount = Slot.ItemCount;
		int32 MaxStackSize = Slot.MaxStackSize;
		Archive << BlockID;
		Archive << ItemCount;
		Archive << MaxStackSize;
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

	if (Version != WorldSaveVersion)
	{
		OutError = FString::Printf(
			TEXT("Unsupported world save version %d (expected %d)."),
			Version,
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
	// allocating anything.
	const int64 Remaining = Reader.TotalSize() - Reader.Tell();
	if (Remaining < static_cast<int64>(SlotCount) * (1 + 4 + 4))
	{
		OutError = TEXT("The quick-slot table is truncated.");
		return false;
	}

	Data.QuickSlots.SetNum(SlotCount);
	for (FSavedQuickSlot& Slot : Data.QuickSlots)
	{
		Reader << Slot.BlockID;
		Reader << Slot.ItemCount;
		Reader << Slot.MaxStackSize;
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
