#include "Items/ItemRegistry.h"

#include "ChunkActor.h"
#include "UI/IconLibrary.h"
#include "VoxelDataTypes.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogItemRegistry, Log, All);

const FItemRegistry& FItemRegistry::Get()
{
	static FItemRegistry Instance;
	return Instance;
}

FItemRegistry::FItemRegistry()
{
	AddBlockItems();
	LoadFromJson();
}

void FItemRegistry::AddBlockItems()
{
	const int32 HighestBlockID = static_cast<int32>(EBlockType::Cable);
	for (int32 BlockID = 1; BlockID <= HighestBlockID; ++BlockID)
	{
		FItemDefinition Definition;
		Definition.ItemID = BlockID;
		Definition.Key = FName(*FString::Printf(TEXT("block_%d"), BlockID));
		Definition.DisplayName = FBlockHelpers::GetBlockDisplayName(static_cast<uint8>(BlockID));
		Definition.MaxStack = 64;
		Definition.BlockID = BlockID;
		Definition.IconBlockID = BlockID;
		AddDefinition(Definition, TEXT("block registry"));
	}
}

void FItemRegistry::LoadFromJson()
{
	const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Items.json"));
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		UE_LOG(LogItemRegistry, Warning, TEXT("Item registry: could not read %s; block items only."), *Path);
		return;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogItemRegistry, Error, TEXT("Item registry: invalid JSON in %s."), *Path);
		return;
	}

	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	if (!Root->TryGetArrayField(TEXT("items"), Items) || !Items)
	{
		UE_LOG(LogItemRegistry, Error, TEXT("Item registry: missing 'items' array in %s."), *Path);
		return;
	}

	for (const TSharedPtr<FJsonValue>& Value : *Items)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !Object->IsValid())
		{
			UE_LOG(LogItemRegistry, Warning, TEXT("Item registry: non-object entry skipped."));
			continue;
		}

		FItemDefinition Definition;
		(*Object)->TryGetNumberField(TEXT("id"), Definition.ItemID);
		FString Key;
		(*Object)->TryGetStringField(TEXT("key"), Key);
		(*Object)->TryGetStringField(TEXT("name"), Definition.DisplayName);
		(*Object)->TryGetNumberField(TEXT("max_stack"), Definition.MaxStack);
		(*Object)->TryGetNumberField(TEXT("block_id"), Definition.BlockID);
		(*Object)->TryGetNumberField(TEXT("icon_block_id"), Definition.IconBlockID);
		(*Object)->TryGetStringField(TEXT("icon"), Definition.IconPath);
		Definition.Key = FName(*Key);

		if (Definition.ItemID <= 0 || Key.IsEmpty() || Definition.DisplayName.IsEmpty())
		{
			UE_LOG(LogItemRegistry, Warning,
				TEXT("Item registry: entry with id=%d key='%s' name='%s' is missing a required field."),
				Definition.ItemID, *Key, *Definition.DisplayName);
			continue;
		}
		if (Definition.MaxStack <= 0)
		{
			Definition.MaxStack = 64;
		}

		AddDefinition(Definition, TEXT("Items.json"));
	}
}

bool FItemRegistry::AddDefinition(const FItemDefinition& Definition, const TCHAR* Source)
{
	if (const FItemDefinition* Existing = ByID.Find(Definition.ItemID))
	{
		// JSON may override a synthesized block row (name/icon), but never its block id.
		if (Definition.ItemID <= 255 && Definition.BlockID == 0)
		{
			FItemDefinition Merged = *Existing;
			Merged.DisplayName = Definition.DisplayName;
			Merged.Key = Definition.Key;
			Merged.MaxStack = Definition.MaxStack;
			Merged.IconBlockID = Definition.IconBlockID;
			Merged.IconPath = Definition.IconPath;
			ByID.Add(Definition.ItemID, Merged);
			ByKey.Add(Merged.Key, Merged.ItemID);
			return true;
		}

		UE_LOG(LogItemRegistry, Warning,
			TEXT("Item registry: duplicate id %d from %s (kept the first entry)."),
			Definition.ItemID, Source);
		return false;
	}

	if (ByKey.Contains(Definition.Key))
	{
		UE_LOG(LogItemRegistry, Warning,
			TEXT("Item registry: duplicate key '%s' from %s."), *Definition.Key.ToString(), Source);
		return false;
	}

	ByID.Add(Definition.ItemID, Definition);
	ByKey.Add(Definition.Key, Definition.ItemID);
	return true;
}

const FItemDefinition* FItemRegistry::Find(const int32 ItemID) const
{
	return ByID.Find(ItemID);
}

const FItemDefinition* FItemRegistry::FindByKey(const FName Key) const
{
	if (const int32* Found = ByKey.Find(Key))
	{
		return ByID.Find(*Found);
	}
	return nullptr;
}

int32 FItemRegistry::GetBlockID(const int32 ItemID) const
{
	const FItemDefinition* Definition = Find(ItemID);
	return Definition ? Definition->BlockID : 0;
}

int32 FItemRegistry::GetMaxStack(const int32 ItemID) const
{
	const FItemDefinition* Definition = Find(ItemID);
	return Definition && Definition->MaxStack > 0 ? Definition->MaxStack : 64;
}

FText FItemRegistry::GetDisplayName(const int32 ItemID) const
{
	if (const FItemDefinition* Definition = Find(ItemID))
	{
		return FText::FromString(Definition->DisplayName);
	}
	return FText::FromString(FString::Printf(TEXT("Item %d"), ItemID));
}

UTexture2D* FItemRegistry::GetIcon(const int32 ItemID) const
{
	if (const TWeakObjectPtr<UTexture2D>* Cached = IconCache.Find(ItemID))
	{
		if (Cached->IsValid())
		{
			return Cached->Get();
		}
	}

	const FItemDefinition* Definition = Find(ItemID);
	if (!Definition)
	{
		return nullptr;
	}

	UTexture2D* Icon = nullptr;
	if (!Definition->IconPath.IsEmpty())
	{
		Icon = LoadObject<UTexture2D>(nullptr, *Definition->IconPath);
	}
	if (!Icon)
	{
		// Authored PNG in Content/UI/Icons, keyed by the item key (e.g. "iron_ingot").
		Icon = LamplighterIcons::GetIcon(Definition->Key);
	}
	if (!Icon && Definition->BlockID > 0)
	{
		Icon = AChunkActor::GetBlockIconTexture(Definition->BlockID);
	}
	if (!Icon && Definition->IconBlockID > 0)
	{
		Icon = AChunkActor::GetBlockIconTexture(static_cast<uint8>(Definition->IconBlockID));
	}

	if (Icon)
	{
		IconCache.Add(ItemID, Icon);
	}
	return Icon;
}

TArray<int32> FItemRegistry::GetAllItemIDs() const
{
	TArray<int32> Ids;
	ByID.GetKeys(Ids);
	Ids.Sort();
	return Ids;
}
