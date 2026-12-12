#include "CraftingSmeltingSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLamplighterCrafting, Log, All);

UCraftingSmeltingSystem::UCraftingSmeltingSystem()
{
	FurnaceBurnTimeRemaining = 0.0f;
	FurnaceTotalBurnTime = 0.0f;
	FurnaceSmeltProgress = 0.0f;
}

bool UCraftingSmeltingSystem::CanCraftTool(EToolTier CurrentTier, EToolTier DesiredTier) const
{
	// Cannot downgrade or craft same tier
	if (static_cast<uint8>(DesiredTier) <= static_cast<uint8>(CurrentTier))
	{
		return false;
	}

	// Must advance sequentially or jump up to highest allowed
	return DesiredTier != EToolTier::None;
}

bool UCraftingSmeltingSystem::CraftTool(EToolTier& CurrentTier, EToolTier DesiredTier, FString& OutMessage)
{
	if (!CanCraftTool(CurrentTier, DesiredTier))
	{
		OutMessage = FString::Printf(TEXT("Cannot craft %s: You already have tier %s or higher."),
			*UEnum::GetValueAsString(DesiredTier), *UEnum::GetValueAsString(CurrentTier));
		return false;
	}

	CurrentTier = DesiredTier;

	FString ToolName = TEXT("Tool");
	switch (DesiredTier)
	{
	case EToolTier::Wood:     ToolName = TEXT("Wooden Pickaxe"); break;
	case EToolTier::Stone:    ToolName = TEXT("Stone Pickaxe"); break;
	case EToolTier::Iron:     ToolName = TEXT("Iron Pickaxe"); break;
	case EToolTier::Diamond:  ToolName = TEXT("Diamond Pickaxe"); break;
	case EToolTier::Obsidian: ToolName = TEXT("Obsidian Pickaxe"); break;
	default: break;
	}

	OutMessage = FString::Printf(TEXT("Successfully crafted %s!"), *ToolName);
	UE_LOG(LogLamplighterCrafting, Log, TEXT("%s"), *OutMessage);
	return true;
}

bool UCraftingSmeltingSystem::LoadFurnaceInput(const uint8 BlockID, const int32 Count)
{
	if (Count <= 0 || GetSmeltResult(BlockID) == 0)
	{
		return false;
	}

	if (FurnaceInputCount > 0 && FurnaceInputBlockID != BlockID)
	{
		return false;
	}

	if (FurnaceInputCount + Count > FurnaceMaxStackSize)
	{
		return false;
	}

	FurnaceInputBlockID = BlockID;
	FurnaceInputCount += Count;
	return true;
}

bool UCraftingSmeltingSystem::LoadFurnaceFuel(const uint8 BlockID, const int32 Count)
{
	if (Count <= 0 || !IsValidFuel(BlockID))
	{
		return false;
	}

	if (FurnaceFuelCount > 0 && FurnaceFuelBlockID != BlockID)
	{
		return false;
	}

	if (FurnaceFuelCount + Count > FurnaceMaxStackSize)
	{
		return false;
	}

	FurnaceFuelBlockID = BlockID;
	FurnaceFuelCount += Count;
	return true;
}

bool UCraftingSmeltingSystem::TakeFurnaceOutput(uint8& OutBlockID, int32& OutCount)
{
	if (FurnaceOutputCount <= 0 || FurnaceOutputBlockID == 0)
	{
		OutBlockID = 0;
		OutCount = 0;
		return false;
	}

	OutBlockID = FurnaceOutputBlockID;
	OutCount = FurnaceOutputCount;
	FurnaceOutputBlockID = 0;
	FurnaceOutputCount = 0;
	return true;
}

float UCraftingSmeltingSystem::GetCookTimeForInput(const uint8 InputBlockID) const
{
	return GetSmeltResult(InputBlockID) != 0 ? DefaultCookTimeSeconds : 0.0f;
}

bool UCraftingSmeltingSystem::HasOutputRoom(const uint8 ResultBlockID) const
{
	if (ResultBlockID == 0)
	{
		return false;
	}

	return FurnaceOutputCount <= 0
		|| (FurnaceOutputBlockID == ResultBlockID && FurnaceOutputCount < FurnaceMaxStackSize);
}

int32 UCraftingSmeltingSystem::GetSmeltResultItem(const int32 ItemID)
{
	switch (ItemID)
	{
	case 7:  return 1001; // Iron Ore      -> Iron Ingot
	case 9:  return 1002; // Gold Ore      -> Gold Ingot
	case 5:  return 1006; // Wood Log      -> Charcoal
	case 18: return 21;   // Sand          -> Glass
	case 3:  return 4;    // Cobblestone   -> Stone
	case 27: return 1005; // Coal Ore      -> Coal
	default: return 0;
	}
}

float UCraftingSmeltingSystem::GetFuelBurnSecondsItem(const int32 ItemID)
{
	switch (ItemID)
	{
	case 27:   return 80.0f; // Coal Ore
	case 1005: return 80.0f; // Coal
	case 1006: return 80.0f; // Charcoal
	case 5:    return 15.0f; // Wood Log
	case 6:    return 10.0f; // Wood Planks
	default:   return 0.0f;
	}
}

bool UCraftingSmeltingSystem::IsValidFuelItem(const int32 ItemID)
{
	return GetFuelBurnSecondsItem(ItemID) > 0.0f;
}

bool UCraftingSmeltingSystem::SmeltItemById(
	const int32 InputItemID,
	const int32 FuelItemID,
	int32& OutItemID,
	FString& OutMessage)
{
	OutItemID = 0;

	const int32 Result = GetSmeltResultItem(InputItemID);
	if (Result == 0)
	{
		OutMessage = TEXT("This item cannot be smelted in a furnace.");
		return false;
	}

	if (FurnaceBurnTimeRemaining <= 0.0f)
	{
		const float FuelDuration = GetFuelBurnSecondsItem(FuelItemID);
		if (FuelDuration <= 0.0f)
		{
			OutMessage = TEXT("Invalid fuel! Use coal, charcoal, wood logs or planks.");
			return false;
		}
		FurnaceBurnTimeRemaining = FuelDuration;
		FurnaceTotalBurnTime = FuelDuration;
	}

	if (FurnaceBurnTimeRemaining + KINDA_SMALL_NUMBER < DefaultCookTimeSeconds)
	{
		OutMessage = TEXT("Not enough burn time to finish this item.");
		return false;
	}

	FurnaceBurnTimeRemaining -= DefaultCookTimeSeconds;
	OutItemID = Result;
	FurnaceSmeltProgress = 1.0f;
	OutMessage = FString::Printf(TEXT("Smelted item %d into item %d."), InputItemID, OutItemID);
	UE_LOG(LogLamplighterCrafting, Log, TEXT("%s [Remaining fuel: %.1fs]"), *OutMessage, FurnaceBurnTimeRemaining);
	return true;
}

bool UCraftingSmeltingSystem::SmeltItem(const uint8 InputBlockID, const uint8 FuelBlockID, uint8& OutResultBlockID, FString& OutMessage)
{
	OutResultBlockID = 0;

	const uint8 Result = GetSmeltResult(InputBlockID);
	if (Result == 0)
	{
		OutMessage = TEXT("This item cannot be smelted in a furnace.");
		return false;
	}

	// One-shot callers supply the fuel themselves. The burn timer still bills the cook time so
	// the same fuel duration rules apply as in the slot-based furnace.
	if (FurnaceBurnTimeRemaining <= 0.0f)
	{
		const float FuelDuration = GetFuelBurnDuration(FuelBlockID);
		if (FuelDuration <= 0.0f)
		{
			OutMessage = TEXT("Invalid fuel! Use Coal Ore, Wood Logs, or Wood Planks.");
			return false;
		}

		FurnaceBurnTimeRemaining = FuelDuration;
		FurnaceTotalBurnTime = FuelDuration;
	}

	if (FurnaceBurnTimeRemaining + KINDA_SMALL_NUMBER < DefaultCookTimeSeconds)
	{
		OutMessage = TEXT("Not enough burn time to finish this item.");
		return false;
	}

	FurnaceBurnTimeRemaining -= DefaultCookTimeSeconds;
	OutResultBlockID = Result;
	FurnaceSmeltProgress = 1.0f;

	OutMessage = FString::Printf(TEXT("Smelted input %d into result %d."), InputBlockID, OutResultBlockID);
	UE_LOG(LogLamplighterCrafting, Log, TEXT("%s [Remaining fuel: %.1fs]"), *OutMessage, FurnaceBurnTimeRemaining);
	return true;
}

bool UCraftingSmeltingSystem::LoadItemFurnaceInput(const int32 ItemID, const int32 Count)
{
	if (Count <= 0 || GetSmeltResultItem(ItemID) == 0)
	{
		return false;
	}
	if (ItemInputCount > 0 && ItemInputID != ItemID)
	{
		return false;
	}
	if (ItemInputCount + Count > ItemFurnaceMaxStack)
	{
		return false;
	}
	ItemInputID = ItemID;
	ItemInputCount += Count;
	return true;
}

bool UCraftingSmeltingSystem::LoadItemFurnaceFuel(const int32 ItemID, const int32 Count)
{
	if (Count <= 0 || !IsValidFuelItem(ItemID))
	{
		return false;
	}
	if (ItemFuelCount > 0 && ItemFuelID != ItemID)
	{
		return false;
	}
	if (ItemFuelCount + Count > ItemFurnaceMaxStack)
	{
		return false;
	}
	ItemFuelID = ItemID;
	ItemFuelCount += Count;
	return true;
}

bool UCraftingSmeltingSystem::AddItemFurnaceOutput(const int32 ItemID, const int32 Count)
{
	if (Count <= 0 || ItemID <= 0)
	{
		return false;
	}
	if (ItemOutputCount > 0 && (ItemOutputID != ItemID
		|| ItemOutputCount + Count > ItemFurnaceMaxStack))
	{
		return false;
	}
	ItemOutputID = ItemID;
	ItemOutputCount += Count;
	return true;
}

bool UCraftingSmeltingSystem::TakeItemFurnaceOutput(int32& OutItemID, int32& OutCount)
{
	if (ItemOutputCount <= 0 || ItemOutputID <= 0)
	{
		OutItemID = 0;
		OutCount = 0;
		return false;
	}
	OutItemID = ItemOutputID;
	OutCount = ItemOutputCount;
	ItemOutputID = 0;
	ItemOutputCount = 0;
	return true;
}

void UCraftingSmeltingSystem::TickItemFurnace(const float DeltaTime)
{
	if (DeltaTime <= 0.0f)
	{
		return;
	}

	const int32 Result = ItemInputID > 0 ? GetSmeltResultItem(ItemInputID) : 0;
	if (ItemInputCount <= 0 || Result == 0)
	{
		ItemCookProgress = 0.0f;
		ItemBurnRemaining = FMath::Max(0.0f, ItemBurnRemaining - DeltaTime);
		return;
	}

	// Output gates the furnace: no fuel is spent while the result cannot be stored.
	if (ItemOutputCount > 0
		&& (ItemOutputID != Result || ItemOutputCount >= ItemFurnaceMaxStack))
	{
		return;
	}

	if (ItemBurnRemaining <= 0.0f)
	{
		if (ItemFuelCount <= 0 || !IsValidFuelItem(ItemFuelID))
		{
			return;
		}
		const float FuelSeconds = GetFuelBurnSecondsItem(ItemFuelID);
		if (FuelSeconds <= 0.0f)
		{
			return;
		}
		ItemBurnRemaining = FuelSeconds;
		--ItemFuelCount;
		if (ItemFuelCount <= 0)
		{
			ItemFuelID = 0;
		}
	}

	float TimeLeft = DeltaTime;
	while (TimeLeft > KINDA_SMALL_NUMBER && ItemInputCount > 0 && ItemOutputCount < ItemFurnaceMaxStack)
	{
		if (ItemBurnRemaining <= 0.0f)
		{
			if (ItemFuelCount <= 0 || !IsValidFuelItem(ItemFuelID))
			{
				break;
			}
			const float FuelSeconds = GetFuelBurnSecondsItem(ItemFuelID);
			if (FuelSeconds <= 0.0f)
			{
				break;
			}
			ItemBurnRemaining = FuelSeconds;
			--ItemFuelCount;
			if (ItemFuelCount <= 0)
			{
				ItemFuelID = 0;
			}
		}

		const float Step = FMath::Min(TimeLeft, ItemBurnRemaining);
		ItemCookProgress += Step;
		ItemBurnRemaining -= Step;
		TimeLeft -= Step;

		while (ItemCookProgress >= DefaultCookTimeSeconds
			&& ItemInputCount > 0
			&& ItemOutputCount < ItemFurnaceMaxStack)
		{
			ItemCookProgress -= DefaultCookTimeSeconds;
			--ItemInputCount;
			if (ItemOutputCount == 0)
			{
				ItemOutputID = Result;
			}
			++ItemOutputCount;
		}

		if (ItemInputCount <= 0)
		{
			ItemCookProgress = 0.0f;
			ItemInputID = 0;
			break;
		}
	}
}

void UCraftingSmeltingSystem::TickFurnace(const float DeltaTime)
{
	if (DeltaTime <= 0.0f)
	{
		return;
	}

	const uint8 Result = GetSmeltResult(FurnaceInputBlockID);

	// The output slot gates the furnace: fuel is not spent while the result cannot be stored.
	if (FurnaceInputCount > 0 && Result != 0 && !HasOutputRoom(Result))
	{
		return;
	}

	// With no cookable input, an already-lit furnace still burns down its current fuel unit but
	// never consumes a new one. This keeps the displayed flame honest after the input is removed.
	if (FurnaceInputCount <= 0 || Result == 0)
	{
		FurnaceSmeltProgress = 0.0f;
		FurnaceBurnTimeRemaining = FMath::Max(0.0f, FurnaceBurnTimeRemaining - DeltaTime);
		if (FurnaceBurnTimeRemaining <= 0.0f)
		{
			FurnaceTotalBurnTime = 0.0f;
		}
		return;
	}

	float TimeLeft = DeltaTime;
	while (TimeLeft > KINDA_SMALL_NUMBER)
	{
		if (FurnaceBurnTimeRemaining <= 0.0f)
		{
			if (FurnaceFuelCount <= 0 || !IsValidFuel(FurnaceFuelBlockID))
			{
				// No fuel: the item keeps its progress and waits.
				return;
			}

			const uint8 ConsumedFuel = FurnaceFuelBlockID;
			const float FuelDuration = GetFuelBurnDuration(ConsumedFuel);
			FurnaceFuelCount = FMath::Max(0, FurnaceFuelCount - 1);
			FurnaceBurnTimeRemaining = FuelDuration;
			FurnaceTotalBurnTime = FuelDuration;
			if (FurnaceFuelCount <= 0)
			{
				FurnaceFuelBlockID = 0;
			}
		}

		// Never advance past the end of the current fuel piece in one step: the leftover time is
		// processed after the next fuel unit is consumed.
		const float Slice = FMath::Min(TimeLeft, FurnaceBurnTimeRemaining);
		FurnaceBurnTimeRemaining = FMath::Max(0.0f, FurnaceBurnTimeRemaining - Slice);
		TimeLeft -= Slice;

		FurnaceSmeltProgress += Slice / DefaultCookTimeSeconds;

		while (FurnaceSmeltProgress >= 1.0f && FurnaceInputCount > 0)
		{
			if (!HasOutputRoom(Result))
			{
				// Keep the fractional progress just below completion; the next item waits for
				// the player to empty the output slot instead of finishing instantly later.
				FurnaceSmeltProgress = FMath::Min(FurnaceSmeltProgress, 1.0f - 1.0e-4f);
				return;
			}

			if (FurnaceOutputCount <= 0)
			{
				FurnaceOutputBlockID = Result;
				FurnaceOutputCount = 1;
			}
			else
			{
				++FurnaceOutputCount;
			}

			--FurnaceInputCount;
			FurnaceSmeltProgress -= 1.0f;

			if (FurnaceInputCount <= 0)
			{
				FurnaceInputBlockID = 0;
				FurnaceSmeltProgress = 0.0f;
				return;
			}
		}
	}
}

float UCraftingSmeltingSystem::GetFuelBurnDuration(const uint8 FuelBlockID)
{
	switch (FuelBlockID)
	{
	case 27: // Coal Ore (charcoal is represented by the same fuel proxy until items exist)
		return 80.0f; // 10 items at 8 s each

	case 5:  // Wood Log
		return 15.0f; // 1 full item + 7 s carry-over

	case 6:  // Wood Planks
		return 10.0f; // 1 full item + 2 s carry-over

	default:
		return 0.0f; // Non-fuel items
	}
}

uint8 UCraftingSmeltingSystem::GetSmeltResult(const uint8 InputBlockID)
{
	switch (InputBlockID)
	{
	case 7:  // Iron Ore -> Iron Block (ingot proxy until ITEM-01)
		return 8;

	case 9:  // Gold Ore -> Gold Block (ingot proxy until ITEM-01)
		return 10;

	case 5:  // Wood Log -> Coal Ore (charcoal proxy until ITEM-01)
		return 27;

	case 18: // Sand -> Glass
		return 21;

	case 3:  // Cobblestone -> Stone
		return 4;

	default:
		return 0; // Not smeltable
	}
}

bool UCraftingSmeltingSystem::IsValidFuel(const uint8 BlockID)
{
	return GetFuelBurnDuration(BlockID) > 0.0f;
}
