#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "VoxelDataTypes.h"
#include "CraftingSmeltingSystem.generated.h"

/**
 * Smelting recipe definition
 */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FSmeltRecipe
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smelting")
	uint8 InputBlockID = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smelting")
	uint8 OutputBlockID = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Smelting")
	float CookTime = 8.0f; // 8 seconds per smelt standard
};

/**
 * One item-mode furnace. Placed Furnace blocks each own a state keyed by their world voxel;
 * the component keeps a default state for the legacy one-shot API and tests.
 */
USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FItemFurnaceState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 InputID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 InputCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 FuelID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 FuelCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 OutputID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 OutputCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	float BurnRemaining = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	float CookProgress = 0.0f;

	bool IsEmpty() const
	{
		return InputCount <= 0 && FuelCount <= 0 && OutputCount <= 0;
	}
};

/**
 * UCraftingSmeltingSystem
 * 
 * Modular system handling:
 * 1. Tool crafting progression at Crafting Tables.
 * 2. Furnace smelting recipes (Iron Ore -> Ingot, Log -> Charcoal, Sand -> Glass, etc.).
 * 3. Fuel burn durations and efficiencies:
 *    - Coal / Charcoal: 80.0s (smelts 10 items)
 *    - Wood Log: 15.0s (smelts ~2 items)
 *    - Wood Planks: 10.0s (smelts ~1 item)
 */
UCLASS(BlueprintType, Blueprintable)
class LAMPLIGHTER_API UCraftingSmeltingSystem : public UObject
{
	GENERATED_BODY()

public:
	UCraftingSmeltingSystem();

	// ==================== CRAFTING ====================

	/**
	 * Checks whether a given tool tier can be crafted based on player progression.
	 * 
	 * @param CurrentTier The player's current equipped tool tier.
	 * @param DesiredTier The tier the player wants to craft.
	 * @return True if craftable.
	 */
	UFUNCTION(BlueprintPure, Category = "Crafting")
	bool CanCraftTool(EToolTier CurrentTier, EToolTier DesiredTier) const;

	/**
	 * Attempts to craft and upgrade the player's tool tier.
	 * 
	 * @param CurrentTier [In/Out] The player's current tool tier, updated on success.
	 * @param DesiredTier The tier to craft.
	 * @param OutMessage User feedback message describing the crafting result.
	 * @return True if crafted successfully.
	 */
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	bool CraftTool(UPARAM(ref) EToolTier& CurrentTier, EToolTier DesiredTier, FString& OutMessage);

	// ==================== SMELTING ====================

	/** Maximum items per furnace stack. Must match the quick-slot stack size. */
	static constexpr int32 FurnaceMaxStackSize = 64;

	/** Default cook time for one item, in seconds (Minecraft parity: 8 s). */
	static constexpr float DefaultCookTimeSeconds = 8.0f;

	/** Remaining burn duration in seconds of current active fuel */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|State")
	float FurnaceBurnTimeRemaining = 0.0f;

	/** Total burn duration in seconds of the current fuel piece */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|State")
	float FurnaceTotalBurnTime = 0.0f;

	/** Normalized smelting progress of the current cooking item [0.0 - 1.0] */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|State")
	float FurnaceSmeltProgress = 0.0f;

	// ==================== FURNACE SLOTS ====================

	/** Input slot: the item currently being smelted. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|Slots")
	uint8 FurnaceInputBlockID = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|Slots")
	int32 FurnaceInputCount = 0;

	/** Fuel slot: one unit is consumed each time the burn timer needs to restart. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|Slots")
	uint8 FurnaceFuelBlockID = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|Slots")
	int32 FurnaceFuelCount = 0;

	/** Output slot: blocks further smelting while it is full. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|Slots")
	uint8 FurnaceOutputBlockID = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|Slots")
	int32 FurnaceOutputCount = 0;

	/** Load a smeltable input stack. Rejects non-smeltable items and a different item in the slot. */
	UFUNCTION(BlueprintCallable, Category = "Smelting|Slots")
	bool LoadFurnaceInput(uint8 BlockID, int32 Count = 1);

	/** Load a valid fuel stack. Rejects non-fuel items and a different fuel in the slot. */
	UFUNCTION(BlueprintCallable, Category = "Smelting|Slots")
	bool LoadFurnaceFuel(uint8 BlockID, int32 Count = 1);

	/** Take the whole output stack, leaving the slot empty. */
	UFUNCTION(BlueprintCallable, Category = "Smelting|Slots")
	bool TakeFurnaceOutput(uint8& OutBlockID, int32& OutCount);

	/** True while at least one second of fuel burn remains. */
	UFUNCTION(BlueprintPure, Category = "Smelting")
	bool IsFurnaceBurning() const { return FurnaceBurnTimeRemaining > 0.0f; }

	/** Cook time for an input, in seconds; 0 when the input is not smeltable. */
	UFUNCTION(BlueprintPure, Category = "Smelting")
	float GetCookTimeForInput(uint8 InputBlockID) const;

	/** Item-id smelting result (ITEM-01b): 0 when the item cannot be smelted. */
	UFUNCTION(BlueprintPure, Category = "Smelting|Items")
	static int32 GetSmeltResultItem(int32 ItemID);

	/** Fuel burn duration for a stable item id (0 when it is not a fuel). */
	UFUNCTION(BlueprintPure, Category = "Smelting|Items")
	static float GetFuelBurnSecondsItem(int32 ItemID);

	UFUNCTION(BlueprintPure, Category = "Smelting|Items")
	static bool IsValidFuelItem(int32 ItemID);

	/**
	 * Item-id one-shot smelt used by the new item path (debug/command/BP migration).
	 * The legacy block-id SmeltItem path is unchanged.
	 */
	UFUNCTION(BlueprintCallable, Category = "Smelting|Items")
	bool SmeltItemById(int32 InputItemID, int32 FuelItemID, int32& OutItemID, FString& OutMessage);

	// ---- Item-mode furnace (ITEM-02b): independent from the legacy block-id slots -------------

	static constexpr int32 ItemFurnaceMaxStack = 64;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 ItemInputID = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 ItemInputCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 ItemFuelID = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 ItemFuelCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 ItemOutputID = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	int32 ItemOutputCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	float ItemBurnRemaining = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting|ItemFurnace")
	float ItemCookProgress = 0.0f;

	bool LoadItemFurnaceInput(int32 ItemID, int32 Count = 1);
	bool LoadItemFurnaceFuel(int32 ItemID, int32 Count = 1);

	/** Restore output that could not be added to the inventory (full slots). */
	bool AddItemFurnaceOutput(int32 ItemID, int32 Count);

	bool TakeItemFurnaceOutput(int32& OutItemID, int32& OutCount);
	void TickItemFurnace(float DeltaTime);

	// ---- Per-voxel item furnaces (CRAFT-02b) ------------------------------------------------
	// The fields above remain the default/legacy state for one-shot calls and tests. Placed
	// Furnace blocks use the map below, keyed by world voxel.

	FItemFurnaceState& FindOrCreateItemFurnace(const FIntVector& Voxel);
	const FItemFurnaceState* FindItemFurnace(const FIntVector& Voxel) const;
	const TMap<FIntVector, FItemFurnaceState>& GetAllItemFurnaces() const { return ItemFurnaces; }
	void RestoreItemFurnaces(const TMap<FIntVector, FItemFurnaceState>& InFurnaces);
	void SetPendingLegacyFurnace(const FItemFurnaceState& State);
	void ClearItemFurnaces();
	bool RemoveItemFurnace(const FIntVector& Voxel);

	bool LoadItemFurnaceInput(FItemFurnaceState& State, int32 ItemID, int32 Count = 1);
	bool LoadItemFurnaceFuel(FItemFurnaceState& State, int32 ItemID, int32 Count = 1);
	bool AddItemFurnaceOutput(FItemFurnaceState& State, int32 ItemID, int32 Count);
	bool TakeItemFurnaceOutput(FItemFurnaceState& State, int32& OutItemID, int32& OutCount);
	void TickItemFurnaceState(FItemFurnaceState& State, float DeltaTime);

	/** Tick every placed furnace; returns true when any state changed. */
	bool TickItemFurnaces(float DeltaTime);

	/** True when the output slot can accept one more unit of ResultBlockID. */
	UFUNCTION(BlueprintPure, Category = "Smelting")
	bool HasOutputRoom(uint8 ResultBlockID) const;

	/** State-based output-room check used by per-voxel servicing. */
	bool HasOutputRoom(const FItemFurnaceState& State, int32 ResultItemID) const;

	/**
	 * One-shot legacy smelt used by simple callers that already own the input and fuel.
	 *
	 * It validates the recipe and bills the current burn timer one cook time; it does not touch
	 * the furnace slots and does not consume items from the player inventory. New UI should use
	 * LoadFurnaceInput/LoadFurnaceFuel + TickFurnace + TakeFurnaceOutput, which is the
	 * authoritative simulation and is what the furnace panel reads.
	 *
	 * @param InputBlockID The raw material block to smelt.
	 * @param FuelBlockID The fuel block used to burn when the timer is empty.
	 * @param OutResultBlockID The resulting smelted item ID.
	 * @param OutMessage Feedback message describing the result.
	 * @return True if smelting successfully produced an item.
	 */
	UFUNCTION(BlueprintCallable, Category = "Smelting")
	bool SmeltItem(uint8 InputBlockID, uint8 FuelBlockID, uint8& OutResultBlockID, FString& OutMessage);

	/**
	 * Advances the authoritative furnace simulation:
	 * - one fuel unit is consumed when the burn timer restarts;
	 * - burn time and cook progress advance only while an item is cooking;
	 * - the output slot pauses the furnace when full;
	 * - partial burn time carries over between items.
	 *
	 * @param DeltaTime Time elapsed in seconds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Smelting")
	void TickFurnace(float DeltaTime);

	/**
	 * Returns the fuel burn duration in seconds for a given block ID.
	 * - Coal (16 or 27) & Charcoal: 80.0s
	 * - Wood Log (5): 15.0s
	 * - Wood Planks (6): 10.0s
	 * - Other: 0.0s (not fuel)
	 */
	UFUNCTION(BlueprintPure, Category = "Smelting")
	static float GetFuelBurnDuration(uint8 FuelBlockID);

	/**
	 * Looks up the output product ID for a given input block.
	 * Returns 0 if input is not smeltable.
	 */
	UFUNCTION(BlueprintPure, Category = "Smelting")
	static uint8 GetSmeltResult(uint8 InputBlockID);

	/**
	 * Returns true if the block ID is a valid furnace fuel.
	 */
	UFUNCTION(BlueprintPure, Category = "Smelting")
	static bool IsValidFuel(uint8 BlockID);

private:
	FItemFurnaceState MakeDefaultState() const;
	void ApplyDefaultState(const FItemFurnaceState& State);
	TMap<FIntVector, FItemFurnaceState> ItemFurnaces;
	FItemFurnaceState PendingLegacyFurnace;
	bool bHasPendingLegacyFurnace = false;
};
