#include "Crafting/CraftingRecipeRegistry.h"

#include "HAL/IConsoleManager.h"
#include "Items/ItemRegistry.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogCraftingRecipes, Log, All);

namespace
{
	constexpr int32 CraftGridSize = 3;
	constexpr int32 CraftPatternMax = 3;

	bool IsPatternSpace(const TCHAR Character)
	{
		return Character == TEXT(' ') || Character == TEXT('\t');
	}

	/** Trim empty rows/columns from a pattern; rows are padded to the same width. */
	void TrimPattern(const TArray<FString>& Pattern, TArray<FString>& OutTrimmed)
	{
		OutTrimmed.Reset();
		if (Pattern.Num() == 0)
		{
			return;
		}

		int32 Width = 0;
		for (const FString& Row : Pattern)
		{
			Width = FMath::Max(Width, Row.Len());
		}
		if (Width == 0)
		{
			return;
		}

		int32 MinRow = MAX_int32;
		int32 MaxRow = -1;
		int32 MinColumn = MAX_int32;
		int32 MaxColumn = -1;
		for (int32 RowIndex = 0; RowIndex < Pattern.Num(); ++RowIndex)
		{
			for (int32 ColumnIndex = 0; ColumnIndex < Width; ++ColumnIndex)
			{
				const TCHAR Character = ColumnIndex < Pattern[RowIndex].Len()
					? Pattern[RowIndex][ColumnIndex]
					: TEXT(' ');
				if (!IsPatternSpace(Character))
				{
					MinRow = FMath::Min(MinRow, RowIndex);
					MaxRow = FMath::Max(MaxRow, RowIndex);
					MinColumn = FMath::Min(MinColumn, ColumnIndex);
					MaxColumn = FMath::Max(MaxColumn, ColumnIndex);
				}
			}
		}

		if (MaxRow < MinRow || MaxColumn < MinColumn)
		{
			return;
		}

		for (int32 RowIndex = MinRow; RowIndex <= MaxRow; ++RowIndex)
		{
			FString TrimmedRow;
			for (int32 ColumnIndex = MinColumn; ColumnIndex <= MaxColumn; ++ColumnIndex)
			{
				TrimmedRow.AppendChar(
					ColumnIndex < Pattern[RowIndex].Len()
						? Pattern[RowIndex][ColumnIndex]
						: TEXT(' '));
			}
			OutTrimmed.Add(TrimmedRow);
		}
	}

	/** Bounding box of the non-empty cells in a 3x3 grid; false when the grid is empty. */
	bool GetGridBounds(
		const TArray<int32>& GridItems,
		int32& OutMinRow,
		int32& OutMaxRow,
		int32& OutMinColumn,
		int32& OutMaxColumn)
	{
		OutMinRow = MAX_int32;
		OutMaxRow = -1;
		OutMinColumn = MAX_int32;
		OutMaxColumn = -1;
		for (int32 Index = 0; Index < GridItems.Num(); ++Index)
		{
			if (GridItems[Index] == 0)
			{
				continue;
			}
			const int32 Row = Index / CraftGridSize;
			const int32 Column = Index % CraftGridSize;
			OutMinRow = FMath::Min(OutMinRow, Row);
			OutMaxRow = FMath::Max(OutMaxRow, Row);
			OutMinColumn = FMath::Min(OutMinColumn, Column);
			OutMaxColumn = FMath::Max(OutMaxColumn, Column);
		}
		return OutMaxRow >= OutMinRow && OutMaxColumn >= OutMinColumn;
	}

	bool MatchShapedPattern(
		const TArray<FString>& Pattern,
		const TMap<TCHAR, int32>& Key,
		const TArray<int32>& GridItems,
		TArray<int32>& OutMatchedCells)
	{
		int32 GridMinRow = 0;
		int32 GridMaxRow = 0;
		int32 GridMinColumn = 0;
		int32 GridMaxColumn = 0;
		if (!GetGridBounds(GridItems, GridMinRow, GridMaxRow, GridMinColumn, GridMaxColumn))
		{
			return false;
		}

		const int32 Height = Pattern.Num();
		const int32 Width = Height > 0 ? Pattern[0].Len() : 0;
		if (Height != GridMaxRow - GridMinRow + 1 || Width != GridMaxColumn - GridMinColumn + 1)
		{
			return false;
		}

		for (int32 Row = 0; Row < Height; ++Row)
		{
			for (int32 Column = 0; Column < Width; ++Column)
			{
				const TCHAR Character = Pattern[Row][Column];
				const int32 Cell = GridItems[(GridMinRow + Row) * CraftGridSize + GridMinColumn + Column];
				if (IsPatternSpace(Character))
				{
					if (Cell != 0)
					{
						return false;
					}
					continue;
				}

				const int32* Ingredient = Key.Find(Character);
				if (!Ingredient || Cell != *Ingredient)
				{
					return false;
				}
			}
		}

		OutMatchedCells.Reset();
		for (int32 Row = GridMinRow; Row <= GridMaxRow; ++Row)
		{
			for (int32 Column = GridMinColumn; Column <= GridMaxColumn; ++Column)
			{
				const int32 Index = Row * CraftGridSize + Column;
				if (GridItems[Index] != 0)
				{
					OutMatchedCells.Add(Index);
				}
			}
		}
		return true;
	}

	TArray<FString> MirrorPattern(const TArray<FString>& Pattern)
	{
		TArray<FString> Mirrored;
		Mirrored.Reserve(Pattern.Num());
		for (const FString& Row : Pattern)
		{
			FString Reversed;
			Reversed.Reserve(Row.Len());
			for (int32 Index = Row.Len() - 1; Index >= 0; --Index)
			{
				Reversed.AppendChar(Row[Index]);
			}
			Mirrored.Add(Reversed);
		}
		return Mirrored;
	}

	int32 CountPatternIngredients(const TArray<FString>& Pattern)
	{
		int32 Count = 0;
		for (const FString& Row : Pattern)
		{
			for (const TCHAR Character : Row)
			{
				if (!IsPatternSpace(Character))
				{
					++Count;
				}
			}
		}
		return Count;
	}

	const TCHAR* StationToString(const ECraftStation Station)
	{
		return Station == ECraftStation::Table ? TEXT("table") : TEXT("hand");
	}
}

const FCraftingRecipeRegistry& FCraftingRecipeRegistry::Get()
{
	static FCraftingRecipeRegistry Instance;
	return Instance;
}

TArray<TPair<int32, int32>> FCraftingRecipe::GetIngredientCounts() const
{
	TMap<int32, int32> Counts;
	if (bShapeless)
	{
		for (const int32 ItemID : ShapelessItems)
		{
			if (ItemID > 0)
			{
				Counts.FindOrAdd(ItemID) += 1;
			}
		}
	}
	else
	{
		for (const FString& Row : Pattern)
		{
			for (const TCHAR Character : Row)
			{
				if (IsPatternSpace(Character))
				{
					continue;
				}
				if (const int32* ItemID = Key.Find(Character))
				{
					Counts.FindOrAdd(*ItemID) += 1;
				}
			}
		}
	}

	TArray<int32> ItemIDs;
	Counts.GetKeys(ItemIDs);
	ItemIDs.Sort();
	TArray<TPair<int32, int32>> Result;
	Result.Reserve(ItemIDs.Num());
	for (const int32 ItemID : ItemIDs)
	{
		Result.Emplace(ItemID, Counts[ItemID]);
	}
	return Result;
}

void FCraftingRecipeRegistry::GetTrimmedPattern(
	const TArray<FString>& Pattern, TArray<FString>& OutTrimmed)
{
	TrimPattern(Pattern, OutTrimmed);
}

TArray<FCraftingRecipe> FCraftingRecipeRegistry::GetRecipesForStation(
	const ECraftStation Station) const
{
	TArray<FCraftingRecipe> Result;
	Result.Reserve(Num());
	for (const FCraftingRecipe& Recipe : ShapedRecipes)
	{
		if (Recipe.Station == ECraftStation::Hand || Station == ECraftStation::Table)
		{
			Result.Add(Recipe);
		}
	}
	for (const FCraftingRecipe& Recipe : ShapelessRecipes)
	{
		if (Recipe.Station == ECraftStation::Hand || Station == ECraftStation::Table)
		{
			Result.Add(Recipe);
		}
	}
	return Result;
}

FCraftingRecipeRegistry::FCraftingRecipeRegistry()
{
	LoadFromJson();
}

void FCraftingRecipeRegistry::LoadFromJson()
{
	const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("Recipes.json"));
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		UE_LOG(LogCraftingRecipes, Warning,
			TEXT("Recipe registry: could not read %s; no recipes available."), *Path);
		return;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogCraftingRecipes, Error, TEXT("Recipe registry: invalid JSON in %s."), *Path);
		return;
	}

	const TArray<TSharedPtr<FJsonValue>>* Recipes = nullptr;
	if (!Root->TryGetArrayField(TEXT("recipes"), Recipes) || !Recipes)
	{
		UE_LOG(LogCraftingRecipes, Error,
			TEXT("Recipe registry: missing 'recipes' array in %s."), *Path);
		return;
	}

	for (const TSharedPtr<FJsonValue>& Value : *Recipes)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !Object->IsValid())
		{
			UE_LOG(LogCraftingRecipes, Warning, TEXT("Recipe registry: non-object entry skipped."));
			continue;
		}

		FCraftingRecipe Recipe;
		FString Id;
		(*Object)->TryGetStringField(TEXT("id"), Id);
		Recipe.Id = FName(*Id);

		FString Station;
		if ((*Object)->TryGetStringField(TEXT("station"), Station))
		{
			if (Station.Equals(TEXT("table"), ESearchCase::IgnoreCase))
			{
				Recipe.Station = ECraftStation::Table;
			}
			else if (!Station.Equals(TEXT("hand"), ESearchCase::IgnoreCase))
			{
				UE_LOG(LogCraftingRecipes, Warning,
					TEXT("Recipe registry: '%s' has unknown station '%s'."), *Id, *Station);
				continue;
			}
		}
		(*Object)->TryGetBoolField(TEXT("mirror"), Recipe.bAllowMirror);

		const TSharedPtr<FJsonObject>* OutputObject = nullptr;
		if (!(*Object)->TryGetObjectField(TEXT("output"), OutputObject)
			|| !OutputObject || !OutputObject->IsValid())
		{
			UE_LOG(LogCraftingRecipes, Warning,
				TEXT("Recipe registry: '%s' is missing its output object."), *Id);
			continue;
		}
		(*OutputObject)->TryGetNumberField(TEXT("item"), Recipe.OutputItemID);
		(*OutputObject)->TryGetNumberField(TEXT("count"), Recipe.OutputCount);

		const TArray<TSharedPtr<FJsonValue>>* Shapeless = nullptr;
		if ((*Object)->TryGetArrayField(TEXT("shapeless"), Shapeless) && Shapeless)
		{
			Recipe.bShapeless = true;
			for (const TSharedPtr<FJsonValue>& ItemValue : *Shapeless)
			{
				int32 ItemID = 0;
				if (ItemValue.IsValid() && ItemValue->TryGetNumber(ItemID))
				{
					Recipe.ShapelessItems.Add(ItemID);
				}
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Pattern = nullptr;
		if ((*Object)->TryGetArrayField(TEXT("pattern"), Pattern) && Pattern)
		{
			for (const TSharedPtr<FJsonValue>& RowValue : *Pattern)
			{
				FString Row;
				if (RowValue.IsValid() && RowValue->TryGetString(Row))
				{
					Recipe.Pattern.Add(Row);
				}
			}

			const TSharedPtr<FJsonObject>* KeyObject = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("key"), KeyObject)
				&& KeyObject && KeyObject->IsValid())
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*KeyObject)->Values)
				{
					int32 ItemID = 0;
					if (Pair.Key.Len() == 1 && Pair.Value.IsValid()
						&& Pair.Value->TryGetNumber(ItemID))
					{
						Recipe.Key.Add(Pair.Key[0], ItemID);
					}
				}
			}
		}

		FString Error;
		if (!ValidateRecipe(Recipe, Error))
		{
			UE_LOG(LogCraftingRecipes, Warning,
				TEXT("Recipe registry: '%s' rejected (%s)."), *Id, *Error);
			continue;
		}

		AddRecipe(Recipe, TEXT("Recipes.json"));
	}

	UE_LOG(LogCraftingRecipes, Display,
		TEXT("Recipe registry: loaded %d shaped and %d shapeless recipes from %s."),
		ShapedRecipes.Num(), ShapelessRecipes.Num(), *Path);

	auto SortByPriority = [](TArray<FCraftingRecipe>& Recipes)
	{
		Recipes.Sort([](const FCraftingRecipe& A, const FCraftingRecipe& B)
		{
			if (A.IngredientCount != B.IngredientCount)
			{
				return A.IngredientCount > B.IngredientCount;
			}
			return A.Id.ToString() < B.Id.ToString();
		});
	};
	SortByPriority(ShapedRecipes);
	SortByPriority(ShapelessRecipes);
}

bool FCraftingRecipeRegistry::AddRecipe(FCraftingRecipe Recipe, const TCHAR* Source)
{
	if (FindById(Recipe.Id))
	{
		UE_LOG(LogCraftingRecipes, Warning,
			TEXT("Recipe registry: duplicate id '%s' from %s."), *Recipe.Id.ToString(), Source);
		return false;
	}

	Recipe.IngredientCount = Recipe.bShapeless
		? Recipe.ShapelessItems.Num()
		: CountPatternIngredients(Recipe.Pattern);

	if (Recipe.bShapeless)
	{
		ShapelessRecipes.Add(MoveTemp(Recipe));
	}
	else
	{
		ShapedRecipes.Add(MoveTemp(Recipe));
	}
	return true;
}

bool FCraftingRecipeRegistry::ValidateRecipe(const FCraftingRecipe& Recipe, FString& OutError)
{
	OutError.Reset();

	if (Recipe.Id.IsNone())
	{
		OutError = TEXT("missing id");
		return false;
	}
	if (Recipe.OutputItemID <= 0 || Recipe.OutputCount <= 0)
	{
		OutError = TEXT("invalid output");
		return false;
	}
	if (Recipe.OutputCount > 64)
	{
		OutError = TEXT("output count above 64");
		return false;
	}
	if (!FItemRegistry::Get().Find(Recipe.OutputItemID))
	{
		OutError = FString::Printf(TEXT("unknown output item %d"), Recipe.OutputItemID);
		return false;
	}

	const bool bHasPattern = Recipe.Pattern.Num() > 0;
	const bool bHasShapeless = Recipe.ShapelessItems.Num() > 0;
	if (bHasPattern == bHasShapeless)
	{
		OutError = TEXT("must be exactly one of pattern or shapeless");
		return false;
	}

	if (bHasShapeless)
	{
		if (Recipe.ShapelessItems.Num() > CraftGridSize * CraftGridSize)
		{
			OutError = TEXT("too many shapeless ingredients");
			return false;
		}
		for (const int32 ItemID : Recipe.ShapelessItems)
		{
			if (ItemID <= 0 || !FItemRegistry::Get().Find(ItemID))
			{
				OutError = FString::Printf(TEXT("unknown shapeless item %d"), ItemID);
				return false;
			}
		}
		return true;
	}

	if (Recipe.Pattern.Num() > CraftPatternMax)
	{
		OutError = TEXT("pattern has more than 3 rows");
		return false;
	}

	const int32 Width = Recipe.Pattern[0].Len();
	if (Width <= 0 || Width > CraftPatternMax)
	{
		OutError = TEXT("pattern row width must be 1..3");
		return false;
	}
	for (const FString& Row : Recipe.Pattern)
	{
		if (Row.Len() != Width)
		{
			OutError = TEXT("pattern rows must have the same width");
			return false;
		}
	}

	int32 UsedCells = 0;
	bool bUsesKey[256] = {};
	for (const FString& Row : Recipe.Pattern)
	{
		for (const TCHAR Character : Row)
		{
			if (IsPatternSpace(Character))
			{
				continue;
			}
			const int32* ItemID = Recipe.Key.Find(Character);
			if (!ItemID || *ItemID <= 0)
			{
				OutError = FString::Printf(TEXT("pattern char '%c' has no key"), Character);
				return false;
			}
			if (!FItemRegistry::Get().Find(*ItemID))
			{
				OutError = FString::Printf(TEXT("unknown key item %d"), *ItemID);
				return false;
			}
			if (Character < 256)
			{
				bUsesKey[Character] = true;
			}
			++UsedCells;
		}
	}

	if (UsedCells == 0)
	{
		OutError = TEXT("pattern has no ingredients");
		return false;
	}

	for (const TPair<TCHAR, int32>& Pair : Recipe.Key)
	{
		if (Pair.Key >= 0 && Pair.Key < 256 && !bUsesKey[Pair.Key])
		{
			OutError = FString::Printf(TEXT("key '%c' is not used by the pattern"), Pair.Key);
			return false;
		}
	}
	return true;
}

bool FCraftingRecipeRegistry::MatchRecipe(
	const FCraftingRecipe& Recipe,
	const TArray<int32>& GridItems,
	TArray<int32>& OutMatchedCells)
{
	OutMatchedCells.Reset();
	if (GridItems.Num() != CraftGridSize * CraftGridSize)
	{
		return false;
	}

	if (Recipe.bShapeless)
	{
		TArray<int32> GridMultiset;
		for (int32 Index = 0; Index < GridItems.Num(); ++Index)
		{
			if (GridItems[Index] != 0)
			{
				GridMultiset.Add(GridItems[Index]);
			}
		}
		TArray<int32> Required = Recipe.ShapelessItems;
		GridMultiset.Sort();
		Required.Sort();
		if (GridMultiset != Required)
		{
			return false;
		}

		for (int32 Index = 0; Index < GridItems.Num(); ++Index)
		{
			if (GridItems[Index] != 0)
			{
				OutMatchedCells.Add(Index);
			}
		}
		return true;
	}

	TArray<FString> Trimmed;
	TrimPattern(Recipe.Pattern, Trimmed);
	if (Trimmed.Num() == 0)
	{
		return false;
	}
	if (MatchShapedPattern(Trimmed, Recipe.Key, GridItems, OutMatchedCells))
	{
		return true;
	}

	if (Recipe.bAllowMirror)
	{
		TArray<FString> Mirrored;
		TrimPattern(MirrorPattern(Trimmed), Mirrored);
		if (Mirrored.Num() > 0 && MatchShapedPattern(Mirrored, Recipe.Key, GridItems, OutMatchedCells))
		{
			return true;
		}
	}

	OutMatchedCells.Reset();
	return false;
}

const FCraftingRecipe* FCraftingRecipeRegistry::FindById(const FName Id) const
{
	if (const FCraftingRecipe* Found = ShapedRecipes.FindByPredicate(
		[&Id](const FCraftingRecipe& Recipe) { return Recipe.Id == Id; }))
	{
		return Found;
	}
	return ShapelessRecipes.FindByPredicate(
		[&Id](const FCraftingRecipe& Recipe) { return Recipe.Id == Id; });
}

TArray<FName> FCraftingRecipeRegistry::GetRecipeIds() const
{
	TArray<FName> Ids;
	Ids.Reserve(Num());
	for (const FCraftingRecipe& Recipe : ShapedRecipes)
	{
		Ids.Add(Recipe.Id);
	}
	for (const FCraftingRecipe& Recipe : ShapelessRecipes)
	{
		Ids.Add(Recipe.Id);
	}
	Ids.Sort([](const FName& A, const FName& B)
	{
		return A.ToString() < B.ToString();
	});
	return Ids;
}

bool FCraftingRecipeRegistry::TryMatch(
	const TArray<int32>& GridItems,
	const ECraftStation Station,
	FCraftingMatch& OutMatch) const
{
	OutMatch = FCraftingMatch();
	if (GridItems.Num() != CraftGridSize * CraftGridSize)
	{
		return false;
	}

	auto StationAllows = [Station](const FCraftingRecipe& Recipe)
	{
		return Recipe.Station == ECraftStation::Hand || Station == ECraftStation::Table;
	};

	// Shaped recipes win; the arrays are sorted by ingredient count then id.
	for (const FCraftingRecipe& Recipe : ShapedRecipes)
	{
		if (!StationAllows(Recipe))
		{
			continue;
		}
		TArray<int32> MatchedCells;
		if (MatchRecipe(Recipe, GridItems, MatchedCells))
		{
			OutMatch.bMatched = true;
			OutMatch.RecipeId = Recipe.Id;
			OutMatch.OutputItemID = Recipe.OutputItemID;
			OutMatch.OutputCount = Recipe.OutputCount;
			OutMatch.MatchedCells = MoveTemp(MatchedCells);
			return true;
		}
	}

	for (const FCraftingRecipe& Recipe : ShapelessRecipes)
	{
		if (!StationAllows(Recipe))
		{
			continue;
		}
		TArray<int32> MatchedCells;
		if (MatchRecipe(Recipe, GridItems, MatchedCells))
		{
			OutMatch.bMatched = true;
			OutMatch.RecipeId = Recipe.Id;
			OutMatch.OutputItemID = Recipe.OutputItemID;
			OutMatch.OutputCount = Recipe.OutputCount;
			OutMatch.MatchedCells = MoveTemp(MatchedCells);
			return true;
		}
	}

	return false;
}

namespace
{
	FAutoConsoleCommand GCraftingListCommand(
		TEXT("mdw.Craft.List"),
		TEXT("List the loaded crafting recipes."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			const FCraftingRecipeRegistry& Registry = FCraftingRecipeRegistry::Get();
			UE_LOG(LogCraftingRecipes, Display,
				TEXT("Crafting recipes loaded: %d."), Registry.Num());
			for (const FName& Id : Registry.GetRecipeIds())
			{
				const FCraftingRecipe* Recipe = Registry.FindById(Id);
				UE_LOG(LogCraftingRecipes, Display,
					TEXT("  %s [%s] -> item %d x%d (%s)"),
					*Id.ToString(),
					StationToString(Recipe->Station),
					Recipe->OutputItemID,
					Recipe->OutputCount,
					Recipe->bShapeless ? TEXT("shapeless") : TEXT("shaped"));
			}
		}));
}
