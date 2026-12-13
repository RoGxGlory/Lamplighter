// LAMPLIGHTER - data-driven crafting recipe registry (CRAFT-01).

#pragma once

#include "CoreMinimal.h"

/** Station that can run a recipe. Hand recipes also work on a crafting table. */
enum class ECraftStation : uint8
{
	Hand = 0,
	Table = 1
};

/** One shaped or shapeless recipe loaded from `Config/Recipes.json`. */
struct LAMPLIGHTER_API FCraftingRecipe
{
	FName Id;
	ECraftStation Station = ECraftStation::Hand;

	/** True for shapeless recipes; shaped recipes use Pattern + Key instead. */
	bool bShapeless = false;

	/** Optional horizontal mirror, used by asymmetric tool recipes later. */
	bool bAllowMirror = false;

	/** Up to 3 rows of up to 3 characters; space means an empty cell. */
	TArray<FString> Pattern;

	/** Pattern character to item id. */
	TMap<TCHAR, int32> Key;

	/** Item multiset for shapeless recipes. */
	TArray<int32> ShapelessItems;

	int32 OutputItemID = 0;
	int32 OutputCount = 0;

	/** Non-space cells; also the shaped-recipe priority key. */
	int32 IngredientCount = 0;

	/** Item id -> required count, ordered by item id (UI, auto-fill, craftable checks). */
	TArray<TPair<int32, int32>> GetIngredientCounts() const;
};

/** Result of matching one 3x3 grid against the registry. */
struct LAMPLIGHTER_API FCraftingMatch
{
	bool bMatched = false;
	FName RecipeId;
	int32 OutputItemID = 0;
	int32 OutputCount = 0;

	/** Grid cell indices (0..8) to consume; empty when nothing matched. */
	TArray<int32> MatchedCells;
};

/**
 * Recipe catalog loaded once from `Config/Recipes.json`.
 *
 * Shaped recipes are trimmed to their used bounding box and matched at any grid offset;
 * shapeless recipes match the exact item multiset. Shaped recipes win over shapeless ones
 * (ingredient count descending, then id ascending), matching the crafting GDD. The registry is
 * pure data: it never touches the world or the player inventory.
 */
class LAMPLIGHTER_API FCraftingRecipeRegistry
{
public:
	static const FCraftingRecipeRegistry& Get();

	/** Recipe by id, or null. */
	const FCraftingRecipe* FindById(FName Id) const;

	/** Number of validated recipes. */
	int32 Num() const { return ShapedRecipes.Num() + ShapelessRecipes.Num(); }

	/** All recipe ids, sorted. */
	TArray<FName> GetRecipeIds() const;

	/** Copies of every recipe available at a station (hand recipes also work at the table). */
	TArray<FCraftingRecipe> GetRecipesForStation(ECraftStation Station) const;

	/** Trimmed pattern rows, exposed for auto-fill/UI (public wrapper around the matcher rule). */
	static void GetTrimmedPattern(const TArray<FString>& Pattern, TArray<FString>& OutTrimmed);

	/**
	 * Match a 3x3 grid (row-major, 0 = empty) at a station.
	 *
	 * On success OutMatch carries the output and the cells to consume. Hand recipes are
	 * eligible at both stations; Table recipes only at Table.
	 */
	bool TryMatch(
		const TArray<int32>& GridItems,
		ECraftStation Station,
		FCraftingMatch& OutMatch) const;

	/** Validate one recipe without registering it (used by tests and future tools). */
	static bool ValidateRecipe(const FCraftingRecipe& Recipe, FString& OutError);

	/** Pure shaped/shapeless matcher, exposed so tests can cover mirror and priority rules. */
	static bool MatchRecipe(
		const FCraftingRecipe& Recipe,
		const TArray<int32>& GridItems,
		TArray<int32>& OutMatchedCells);

private:
	FCraftingRecipeRegistry();

	void LoadFromJson();
	bool AddRecipe(FCraftingRecipe Recipe, const TCHAR* Source);

	TArray<FCraftingRecipe> ShapedRecipes;
	TArray<FCraftingRecipe> ShapelessRecipes;
};
