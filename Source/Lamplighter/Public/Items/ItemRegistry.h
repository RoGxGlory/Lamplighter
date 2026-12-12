// LAMPLIGHTER - stable item registry (ITEM-01).

#pragma once

#include "CoreMinimal.h"

class UTexture2D;

/**
 * One item definition.
 *
 * Item ids 1..255 mirror block ids so existing worlds and Blueprint assets keep working.
 * Non-block items start at 1000. Icon block ids are provisional art: the UI reuses an existing
 * block texture until an authored item icon exists; `icon` is the future asset path.
 */
struct LAMPLIGHTER_API FItemDefinition
{
	int32 ItemID = 0;
	FName Key;
	FString DisplayName;
	int32 MaxStack = 64;
	int32 BlockID = 0;
	int32 IconBlockID = 0;
	FString IconPath;
};

/**
 * Data-driven item catalog loaded once from `Config/Items.json`.
 *
 * Block items are synthesized from the EBlockType registry; JSON adds non-block items and may
 * override a block row. Duplicate ids/keys are rejected and logged. The singleton must be
 * initialized on the Game Thread; UI/Gameplay are the only callers.
 */
class LAMPLIGHTER_API FItemRegistry
{
public:
	static const FItemRegistry& Get();

	const FItemDefinition* Find(int32 ItemID) const;
	const FItemDefinition* FindByKey(FName Key) const;

	/** Placeable block id, or 0 for a non-block item. */
	int32 GetBlockID(int32 ItemID) const;

	/** Max stack size, defaulting to 64 for unknown ids. */
	int32 GetMaxStack(int32 ItemID) const;

	/** Player-facing name, localizable later; falls back to "Item <id>". */
	FText GetDisplayName(int32 ItemID) const;

	/** Icon from the provisional icon block or the future asset path; null when absent. */
	UTexture2D* GetIcon(int32 ItemID) const;

	/** All registered ids, sorted ascending. */
	TArray<int32> GetAllItemIDs() const;

private:
	FItemRegistry();

	void AddBlockItems();
	void LoadFromJson();
	bool AddDefinition(const FItemDefinition& Definition, const TCHAR* Source);

	TMap<int32, FItemDefinition> ByID;
	TMap<FName, int32> ByKey;
	mutable TMap<int32, TWeakObjectPtr<UTexture2D>> IconCache;
};
