// LAMPLIGHTER - native 3x3 crafting table panel with drag/drop (CRAFT-01b/c).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Crafting/CraftingRecipeRegistry.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "CraftingWidget.generated.h"

class AWorldGenerator;
class UBorder;
class UButton;
class UCanvasPanel;
class UHorizontalBox;
class UImage;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class UCraftingWidget;

/** Per-row click proxy for the recipe book (UMG dynamic delegates need a UObject). */
UCLASS()
class LAMPLIGHTER_API UCraftingRecipeProxy : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TWeakObjectPtr<UCraftingWidget> Owner;

	FName RecipeId;

	UFUNCTION()
	void HandleClicked();
};

/**
 * One grid or quick-slot cell. It handles click (place/return one) and manual drag/drop
 * (move/merge the whole stack) without relying on the UMG drag manager, so a destination can be
 * resolved from cached geometry deterministically.
 */
UCLASS()
class LAMPLIGHTER_API UCraftSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Populate before the widget is added to the panel; RebuildWidget creates the frame. */
	void Setup(
		UCraftingWidget* InOwner,
		int32 InIndex,
		bool bInInventorySlot,
		int32 InItemID,
		int32 InItemCount);

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void NativeOnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& MouseEvent) override;

	int32 GetSlotIndex() const { return Index; }
	bool IsInventorySlot() const { return bInventorySlot; }

private:
	void ApplyBackground(bool bHovered);

	UPROPERTY()
	TObjectPtr<UBorder> Frame;

	TWeakObjectPtr<UCraftingWidget> Owner;
	int32 Index = 0;
	bool bInventorySlot = false;
	int32 ItemID = 0;
	int32 ItemCount = 0;
	bool bPressed = false;
	bool bDragging = false;
	FVector2D PressScreenPosition = FVector2D::ZeroVector;
};

/**
 * Native crafting table panel: a 3x3 grid filled from the quick slots, a live recipe preview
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

	/** Cell click entry point (one unit). */
	void HandleSlotClicked(int32 Index, bool bInventorySlot);

	/** Right-click entry point: move half of the stack (rounded up). */
	void HandleSlotRightClicked(int32 Index, bool bInventorySlot);

	/** Place Count items of ItemID into one grid cell (bench/drag helper). */
	bool PlaceItemInGrid(int32 CellIndex, int32 ItemID, int32 Count = 1);

	/** Consume the matched grid cells, grant the output and refresh. False when no recipe. */
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	bool CraftCurrentRecipe();

	/** Fill the 3x3 grid from the quick slots according to a recipe (recipe book click). */
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	void SelectRecipe(FName RecipeId);

	/** True when the current grid matches a recipe (used by tests/Blueprint). */
	UFUNCTION(BlueprintPure, Category = "Crafting")
	bool HasCraftableRecipe() const;

	// -- drag/drop, called by UCraftSlotWidget -----------------------------------------------
	void BeginDragFromSlot(int32 Index, bool bInventorySlot);
	void UpdateDrag(const FVector2D& ScreenPosition);
	void EndDrag(const FVector2D& ScreenPosition);
	bool IsDragging() const { return DragState.bActive; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION()
	void HandleCraft();

	UFUNCTION()
	void HandleClear();

	UFUNCTION()
	void HandleClose();

	UFUNCTION()
	void HandleToggleRecipeFilter();

private:
	struct FGridCell
	{
		int32 ItemID = 0;
		int32 Count = 0;
		bool IsEmpty() const { return ItemID <= 0 || Count <= 0; }
	};

	struct FDragState
	{
		bool bActive = false;
		int32 ItemID = 0;
		int32 Count = 0;
		int32 SourceIndex = 0;
		bool bFromInventory = false;
	};

	void BuildLayout();
	void BuildDragGhost();
	void BuildRecipeBook(UHorizontalBox* MainRow);
	void RefreshRecipeBook();
	bool CanCraftRecipe(const FCraftingRecipe& Recipe) const;
	FText GetIngredientSummary(const FCraftingRecipe& Recipe) const;
	void RefreshAll();
	void RefreshGrid();
	void RefreshInventory();
	void RefreshOutput();
	void UpdateDragGhost(const FVector2D& ScreenPosition);

	UCraftSlotWidget* MakeSlotWidget(int32 Index, bool bInventorySlot, const FGridCell& Cell);
	void AddSlotToRow(UHorizontalBox* Row, int32 Index, bool bInventorySlot, const FGridCell& Cell);
	UCraftSlotWidget* FindSlotUnder(const FVector2D& ScreenPosition) const;

	bool BuildMatch(FCraftingMatch& OutMatch) const;
	uint32 ComputeInventorySignature() const;
	bool TakeFromInventory(int32 ItemID, int32 Count);
	bool TakeFromInventorySlot(int32 SlotIndex, int32 ItemID, int32 Count);
	void TransferGridToGrid(int32 SourceIndex, int32 TargetIndex);
	void TransferInventoryToGrid(int32 SourceSlot, int32 TargetCell);
	void TransferGridToInventory(int32 SourceCell, int32 TargetSlot);
	void TransferInventoryToInventory(int32 SourceSlot, int32 TargetSlot);
	void GrantOutput(int32 ItemID, int32 Count);
	void SpawnOverflow(int32 ItemID, int32 Count);
	void ReturnGridCell(int32 Index);
	void ReturnAllGridItems();

	UPROPERTY()
	TObjectPtr<UCanvasPanel> RootCanvas;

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
	TObjectPtr<UScrollBox> RecipeScroll;

	UPROPERTY()
	TObjectPtr<UButton> RecipeFilterButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> RecipeFilterText;

	UPROPERTY()
	TArray<TObjectPtr<UCraftingRecipeProxy>> RecipeProxies;

	UPROPERTY()
	TObjectPtr<UBorder> DragGhost;

	UPROPERTY()
	TObjectPtr<UImage> DragGhostIcon;

	UPROPERTY()
	TObjectPtr<UTextBlock> DragGhostCount;

	UPROPERTY()
	TArray<TObjectPtr<UCraftSlotWidget>> GridSlots;

	UPROPERTY()
	TArray<TObjectPtr<UCraftSlotWidget>> InventorySlots;

	TWeakObjectPtr<AWorldGenerator> CraftingGenerator;
	TArray<FGridCell> GridCells;
	FDragState DragState;
	float RefreshAccumulator = 0.0f;
	uint32 LastInventorySignature = 0;
	bool bShowCraftableOnly = false;
};
