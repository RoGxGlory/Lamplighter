// LAMPLIGHTER - native 3x3 crafting table panel (CRAFT-01b).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Crafting/CraftingRecipeRegistry.h"
#include "CraftingWidget.generated.h"

class AWorldGenerator;
class UButton;
class UHorizontalBox;
class UImage;
class UTextBlock;
class UVerticalBox;
class UCraftingWidget;

/**
 * One click proxy per grid/inventory cell; UMG dynamic delegates cannot bind lambdas with an
 * index, so every cell owns a small UObject that forwards its index.
 */
UCLASS()
class LAMPLIGHTER_API UCraftingSlotProxy : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TWeakObjectPtr<UCraftingWidget> Owner;

	int32 Index = 0;
	bool bInventorySlot = false;

	UFUNCTION()
	void HandleClicked();
};

/**
 * Native crafting table panel: a 3x3 grid filled by clicking quick slots, a live recipe preview
 * and a CRAFT button. It owns only the transient grid contents; the inventory and the recipe
 * registry remain authoritative. Closing returns every grid stack to the player.
 */
UCLASS()
class LAMPLIGHTER_API UCraftingWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Open the panel at a crafting table and refresh from the current inventory. */
	void ShowCraftingTable(AWorldGenerator* Generator);

	/** Return grid contents to the player and hide the panel. */
	void HideCraftingTable();

	bool IsCraftingVisible() const { return IsVisible(); }

	/** Cell click entry point used by the proxies. */
	void HandleSlotClicked(int32 Index, bool bInventorySlot);

	/** Place Count items of ItemID into one grid cell (used by the bench and future drag-drop). */
	bool PlaceItemInGrid(int32 CellIndex, int32 ItemID, int32 Count = 1);

	/** Consume the matched grid cells, grant the output and refresh. False when no recipe. */
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	bool CraftCurrentRecipe();

	/** True when the current grid matches a recipe (used by tests/Blueprint). */
	UFUNCTION(BlueprintPure, Category = "Crafting")
	bool HasCraftableRecipe() const;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION()
	void HandleCraft();

	UFUNCTION()
	void HandleClear();

	UFUNCTION()
	void HandleClose();

private:
	struct FGridCell
	{
		int32 ItemID = 0;
		int32 Count = 0;
		bool IsEmpty() const { return ItemID <= 0 || Count <= 0; }
	};

	void BuildLayout();
	void RefreshAll();
	void RefreshGrid();
	void RefreshInventory();
	void RefreshOutput();

	UButton* MakeSlotButton(int32 Index, bool bInventorySlot, const FGridCell& Cell);
	void AddSlotToRow(UHorizontalBox* Row, int32 Index, bool bInventorySlot, const FGridCell& Cell);

	bool BuildMatch(FCraftingMatch& OutMatch) const;
	uint32 ComputeInventorySignature() const;
	bool TakeFromInventory(int32 ItemID, int32 Count);
	void ReturnGridCell(int32 Index);
	void ReturnAllGridItems();
	void GrantOutput(int32 ItemID, int32 Count);
	void SpawnOverflow(int32 ItemID, int32 Count);

	UPROPERTY()
	TObjectPtr<UVerticalBox> GridBox;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> InventoryBox;

	UPROPERTY()
	TObjectPtr<UImage> OutputIcon;

	UPROPERTY()
	TObjectPtr<UTextBlock> OutputText;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY()
	TObjectPtr<UButton> CraftButton;

	UPROPERTY()
	TArray<TObjectPtr<UCraftingSlotProxy>> SlotProxies;

	TWeakObjectPtr<AWorldGenerator> CraftingGenerator;
	TArray<FGridCell> GridCells;
	float RefreshAccumulator = 0.0f;
	uint32 LastInventorySignature = 0;
};
