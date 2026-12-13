#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Blueprint/UserWidget.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/DataTable.h"
#include "QuickSlotsInventorySystem.generated.h"

/** Represents an item entry in a quick slot */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FQuickSlotData
{
	GENERATED_BODY()

	/** Stable item id: 1..255 mirror block ids, 1000+ are non-block items. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 ItemID = 0;

	/** Legacy block id for Blueprint HUD/placement; 0 for non-block items. Kept in sync. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	uint8 BlockID = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 ItemCount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 MaxStackSize = 64;

	bool IsEmpty() const { return ItemCount <= 0 || (ItemID <= 0 && BlockID == 0); }
};

/**
 * UQuickSlotsInventorySystem
 * 
 * Modular inventory management subsystem for the player's 9 quickslots.
 * Directly integrates with the player's AC_Inventory actor component and WB_QuickSlots widget.
 * 
 * Responsibilities:
 * 1. 9-slot inventory data model (64 items max per stack).
 * 2. Ingesting dropped item pickups into the player's quickslots.
 * 3. Interfacing with AC_Inventory and WB_HUD to locate the active on-screen WB_QuickSlots widget.
 * 4. Updating slot Image brushes (ImageItem1..9) with block textures from ChunkActor::GetBlockIconTexture.
 * 5. Updating ItemName display for the selected slot and dispatching ProcessBlock with S_Block_Data.
 */
UCLASS(BlueprintType, Blueprintable)
class LAMPLIGHTER_API UQuickSlotsInventorySystem : public UObject
{
	GENERATED_BODY()

public:
	UQuickSlotsInventorySystem();

	/** Total quick slots available (9 slots, matching WB_QuickSlots) */
	static constexpr int32 NUM_QUICK_SLOTS = 9;

	/**
	 * Remove up to Count items of ItemID from the quick slots.
	 *
	 * Slots are consumed in order and the HUD is refreshed for every changed slot. Returns the
	 * number actually removed; the caller handles any overflow (e.g. a crafting grid).
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	static int32 RemoveItemFromPlayerInventoryById(
		AActor* PlayerActor,
		int32 ItemID,
		int32 Count);

	/** Remove up to Count items of ItemID from one specific quick slot (drag/drop source). */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	static int32 RemoveItemFromPlayerInventorySlot(
		AActor* PlayerActor,
		int32 SlotIndex,
		int32 ItemID,
		int32 Count);

	/** Refresh every quick-slot icon/name/count after a direct SetQuickSlotData write. */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	static void RefreshPlayerQuickSlotHud(AActor* PlayerActor);

	/**
	 * Select a quick slot through the HUD's own SelectedSlotID event (falls back to writing the
	 * SelectedID/SelectedSlotID properties). Returns true when the HUD was updated.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	static bool SetSelectedQuickSlotIndex(UUserWidget* QuickSlotsWidget, int32 SlotIndex);

	/** Half of a non-empty stack, rounded up (1 → 1, 3 → 2, 7 → 4, 64 → 32; 0 → 0). */
	UFUNCTION(BlueprintPure, Category = "Inventory")
	static int32 GetStackSplitCount(int32 Count);

	/** Maximum items per slot for stackable blocks */
	static constexpr int32 MAX_STACK_SIZE = 64;

	/**
	 * Ingests an item pickup into the player's quickslots inventory.
	 * Resolves the player's AC_Inventory component, stores the item, and updates WB_QuickSlots.
	 * 
	 * @param PlayerActor The player pawn/character actor picking up the item.
	 * @param BlockID The ID of the picked up block.
	 * @param Count Number of items to add.
	 * @param OutRemainingCount Number of items that could not fit (if inventory is full).
	 * @return True if at least one item was successfully added to quickslots.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|QuickSlots")
	static bool TryAddItemToPlayerInventory(
		AActor* PlayerActor,
		uint8 BlockID,
		int32 Count,
		int32& OutRemainingCount
	);

	/**
	 * Item-id variant used by the registry/crafting/loot paths. Non-block items use ids >= 1000;
	 * the legacy BlockID mirror is resolved from the registry.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|QuickSlots")
	static bool TryAddItemToPlayerInventoryById(
		AActor* PlayerActor,
		int32 ItemID,
		int32 Count,
		int32& OutRemainingCount
	);

	/**
	 * Resolves the active, on-screen WB_QuickSlots widget for a player.
	 * Traverses PlayerActor -> AC_Inventory -> WB_HUD -> WB_QuickSlots,
	 * with viewport fallback (strictly excluding Class Default Objects).
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|QuickSlots")
	static UUserWidget* ResolveQuickSlotsWidget(AActor* PlayerActor);

	/**
	 * Updates the visual display of a specific slot on WB_QuickSlots.
	 * Sets the ImageItem brush to the block's icon texture and makes it visible.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|QuickSlots")
	static void RefreshQuickSlotVisual(
		UUserWidget* QuickSlotsWidget,
		int32 SlotIndex, // 1 to 9
		uint8 BlockID,
		int32 ItemCount,
		const FName& BlockName
	);

	/** Returns slot data for a specific slot index (0 to 8) from global player quickslots */
	UFUNCTION(BlueprintPure, Category = "Inventory|QuickSlots")
	static FQuickSlotData GetQuickSlotData(int32 SlotIndex);

	/**
	 * Quantity of items in a quick slot (0 when the slot is empty or the index is out of range).
	 * 0-based index: 0..8. This is the reliable read for "how many do I have here" — it
	 * never reports a stale count for a slot whose block was consumed.
	 */
	UFUNCTION(BlueprintPure, Category = "Inventory|QuickSlots")
	static int32 GetQuickSlotItemCount(int32 SlotIndex);

	/** Block ID stored in a quick slot (0 when the slot is empty or the index is out of range). */
	UFUNCTION(BlueprintPure, Category = "Inventory|QuickSlots")
	static uint8 GetQuickSlotBlockID(int32 SlotIndex);

	/** Stable item ID stored in a quick slot (0 when the slot is empty). */
	UFUNCTION(BlueprintPure, Category = "Inventory|QuickSlots")
	static int32 GetQuickSlotItemID(int32 SlotIndex);

	/** Quantity in the slot the player currently has selected (0 when that slot is empty). */
	UFUNCTION(BlueprintPure, Category = "Inventory|QuickSlots")
	static int32 GetSelectedQuickSlotItemCount(UUserWidget* QuickSlotsWidget);

	/** Sets slot data directly in global player quickslots */
	UFUNCTION(BlueprintCallable, Category = "Inventory|QuickSlots")
	static void SetQuickSlotData(int32 SlotIndex, const FQuickSlotData& InData);

	/** Returns all 9 quick slots */
	UFUNCTION(BlueprintPure, Category = "Inventory|QuickSlots")
	static TArray<FQuickSlotData> GetAllQuickSlots();

	/** Empties all 9 quick slots. Used when a new world starts or a save has no inventory. */
	UFUNCTION(BlueprintCallable, Category = "Inventory|QuickSlots")
	static void ClearAllQuickSlots();

	/**
	 * Drops 1 item from the player's inventory.
	 * If not in an inventory panel: drops 1 from the currently highlighted quickslot (launched ~2.5 blocks forward).
	 * If in an inventory panel: drops 1 from the currently hovered mouse slot.
	 * 
	 * @param PlayerActor The player character.
	 * @param SlotIndexOverride If >= 0, forces dropping from this specific 0-based slot index.
	 * @return True if an item was successfully dropped.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|Drop")
	static bool DropItemFromInventory(AActor* PlayerActor, int32 SlotIndexOverride = -1);

	/**
	 * Sets the currently hovered slot (for container/inventory UI support).
	 * Call this from inventory widgets (chest, crate, barrel, backpack, quickslots) on mouse enter.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|UI")
	static void SetHoveredInventorySlot(int32 SlotIndex, uint8 BlockID = 0, UObject* SourceContainer = nullptr);

	/** Clears the currently hovered slot on mouse leave */
	UFUNCTION(BlueprintCallable, Category = "Inventory|UI")
	static void ClearHoveredInventorySlot();

	/** Returns currently hovered slot index (-1 if none) */
	UFUNCTION(BlueprintPure, Category = "Inventory|UI")
	static int32 GetHoveredSlotIndex();

	/** Returns true if the player is currently inside an inventory panel (mouse cursor visible or container open) */
	UFUNCTION(BlueprintPure, Category = "Inventory|UI")
	static bool IsInInventoryPanel(AActor* PlayerActor);

	/**
	 * Updates the opacity and visibility of an item image slot.
	 * If slot has an item (ItemCount > 0 && BlockID != 0): Opacity = 1.0, Visibility = Visible.
	 * If slot is empty: Opacity = 0.0, Visibility = Hidden.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|QuickSlots")
	static void UpdateSlotOpacity(UWidget* SlotWidget, bool bHasItem);

	/**
	 * Updates the opacity and visibility of ALL 9 quickslots on WB_QuickSlots based on current inventory data.
	 * Slots with items have opacity = 1.0; empty slots have opacity = 0.0.
	 */
	UFUNCTION(BlueprintCallable, Category = "Inventory|QuickSlots")
	static void UpdateAllQuickSlotOpacities(UUserWidget* QuickSlotsWidget);

	/** Returns the 0-based index of the currently highlighted/selected quickslot on WB_QuickSlots (0..8) */
	UFUNCTION(BlueprintPure, Category = "Inventory|QuickSlots")
	static int32 GetSelectedQuickSlotIndex(UUserWidget* QuickSlotsWidget);

	/** Backward compatibility instance wrappers */
	FQuickSlotData GetSlotData(int32 SlotIndex) const { return GetQuickSlotData(SlotIndex); }
	void SetSlotData(int32 SlotIndex, const FQuickSlotData& InData) { SetQuickSlotData(SlotIndex, InData); }

private:
	/** Internal slot array */
	UPROPERTY()
	TArray<FQuickSlotData> QuickSlots;
};
