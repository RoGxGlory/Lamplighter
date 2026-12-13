// LAMPLIGHTER - crafting recipe registry tests (CRAFT-01).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Crafting/CraftingRecipeRegistry.h"

namespace
{
	TArray<int32> EmptyCraftGrid()
	{
		TArray<int32> Grid;
		Grid.Init(0, 9);
		return Grid;
	}

	FCraftingRecipe MakeMirrorRecipe(const bool bAllowMirror)
	{
		FCraftingRecipe Recipe;
		Recipe.Id = FName(TEXT("test_mirror"));
		Recipe.Station = ECraftStation::Hand;
		Recipe.Pattern.Add(TEXT("AB"));
		Recipe.Key.Add(TEXT('A'), 1);
		Recipe.Key.Add(TEXT('B'), 2);
		Recipe.OutputItemID = 6;
		Recipe.OutputCount = 1;
		Recipe.bAllowMirror = bAllowMirror;
		Recipe.IngredientCount = 2;
		return Recipe;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCraftingRegistryMatchTest,
	"Lamplighter.Crafting.RegistryMatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCraftingRegistryMatchTest::RunTest(const FString& Parameters)
{
	const FCraftingRecipeRegistry& Registry = FCraftingRecipeRegistry::Get();
	TestTrue(TEXT("recipes loaded"), Registry.Num() >= 13);
	TestNotNull(TEXT("iron block recipe is present"), Registry.FindById(FName(TEXT("iron_block"))));
	TestNotNull(TEXT("planks recipe is present"), Registry.FindById(FName(TEXT("planks_from_log"))));

	const TArray<FCraftingRecipe> HandRecipes =
		Registry.GetRecipesForStation(ECraftStation::Hand);
	TestTrue(TEXT("hand recipe list is populated"), HandRecipes.Num() >= 5);
	bool bHasHandTable = false;
	bool bHasTableBlock = false;
	for (const FCraftingRecipe& Recipe : HandRecipes)
	{
		TestEqual(TEXT("hand list only contains hand recipes"),
			static_cast<int32>(Recipe.Station), static_cast<int32>(ECraftStation::Hand));
		bHasHandTable = bHasHandTable || Recipe.Id == FName(TEXT("crafting_table"));
		bHasTableBlock = bHasTableBlock || Recipe.Id == FName(TEXT("iron_block"));
	}
	TestTrue(TEXT("hand list contains the crafting table"), bHasHandTable);
	TestFalse(TEXT("hand list excludes table-only recipes"), bHasTableBlock);

	const TArray<FCraftingRecipe> TableRecipes =
		Registry.GetRecipesForStation(ECraftStation::Table);
	TestTrue(TEXT("table list contains every recipe"), TableRecipes.Num() >= HandRecipes.Num());

	if (const FCraftingRecipe* TableRecipe = Registry.FindById(FName(TEXT("crafting_table"))))
	{
		const TArray<TPair<int32, int32>> Ingredients = TableRecipe->GetIngredientCounts();
		TestEqual(TEXT("table recipe has one ingredient kind"), Ingredients.Num(), 1);
		if (Ingredients.Num() == 1)
		{
			TestEqual(TEXT("table uses planks"), Ingredients[0].Key, 6);
			TestEqual(TEXT("table needs four planks"), Ingredients[0].Value, 4);
		}
	}

	FCraftingMatch Match;

	// Shapeless log -> planks.
	TArray<int32> Grid = EmptyCraftGrid();
	Grid[0] = 5;
	TestTrue(TEXT("one log crafts planks"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));
	TestEqual(TEXT("planks recipe id"), Match.RecipeId, FName(TEXT("planks_from_log")));
	TestEqual(TEXT("planks output"), Match.OutputItemID, 6);
	TestEqual(TEXT("planks count"), Match.OutputCount, 4);
	TestEqual(TEXT("planks consumes the log cell"), Match.MatchedCells.Num(), 1);
	if (Match.MatchedCells.Num() == 1)
	{
		TestEqual(TEXT("planks cell index"), Match.MatchedCells[0], 0);
	}

	// Shapeless hand recipes stay available at the table.
	TestTrue(TEXT("hand recipe works at the table"),
		Registry.TryMatch(Grid, ECraftStation::Table, Match));

	// Shaped vertical sticks.
	Grid = EmptyCraftGrid();
	Grid[0] = 6;
	Grid[3] = 6;
	TestTrue(TEXT("two vertical planks craft sticks"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));
	TestEqual(TEXT("sticks output"), Match.OutputItemID, 1007);
	TestEqual(TEXT("sticks count"), Match.OutputCount, 4);
	TestEqual(TEXT("sticks consume two cells"), Match.MatchedCells.Num(), 2);

	// Horizontal planks are not the stick shape.
	Grid = EmptyCraftGrid();
	Grid[0] = 6;
	Grid[1] = 6;
	TestFalse(TEXT("horizontal planks do not craft sticks"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));

	// 2x2 crafting table and an offset placement.
	Grid = EmptyCraftGrid();
	Grid[0] = 6;
	Grid[1] = 6;
	Grid[3] = 6;
	Grid[4] = 6;
	TestTrue(TEXT("four planks craft a table"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));
	TestEqual(TEXT("table output"), Match.OutputItemID, 15);

	Grid = EmptyCraftGrid();
	Grid[1] = 6;
	Grid[2] = 6;
	Grid[4] = 6;
	Grid[5] = 6;
	TestTrue(TEXT("the table shape matches at an offset"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));
	TestEqual(TEXT("offset table output"), Match.OutputItemID, 15);

	// 2x2 hand grid maps to 9-grid cells 0,1,3,4.
	TArray<int32> HandGrid;
	HandGrid.Init(0, 9);
	HandGrid[0] = 6;
	HandGrid[1] = 6;
	HandGrid[3] = 6;
	HandGrid[4] = 6;
	TestTrue(TEXT("2x2 hand grid crafts a table"),
		Registry.TryMatch(HandGrid, ECraftStation::Hand, Match));
	TestEqual(TEXT("2x2 hand table output"), Match.OutputItemID, 15);

	HandGrid.Init(0, 9);
	HandGrid[0] = 6;
	HandGrid[3] = 6;
	TestTrue(TEXT("2x2 vertical planks craft sticks"),
		Registry.TryMatch(HandGrid, ECraftStation::Hand, Match));
	TestEqual(TEXT("2x2 hand sticks output"), Match.OutputItemID, 1007);

	// 3x3 iron block is table-only.
	Grid = EmptyCraftGrid();
	for (int32& Cell : Grid)
	{
		Cell = 1001;
	}
	TestFalse(TEXT("iron block cannot be made by hand"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));
	TestTrue(TEXT("nine ingots make an iron block"),
		Registry.TryMatch(Grid, ECraftStation::Table, Match));
	TestEqual(TEXT("iron block output"), Match.OutputItemID, 8);
	TestEqual(TEXT("iron block count"), Match.OutputCount, 1);
	TestEqual(TEXT("iron block consumes nine cells"), Match.MatchedCells.Num(), 9);

	// Reverse shapeless block -> ingots.
	Grid = EmptyCraftGrid();
	Grid[4] = 8;
	TestTrue(TEXT("an iron block returns nine ingots"),
		Registry.TryMatch(Grid, ECraftStation::Table, Match));
	TestEqual(TEXT("ingot output"), Match.OutputItemID, 1001);
	TestEqual(TEXT("ingot count"), Match.OutputCount, 9);

	// Extra items prevent a match (exact multiset).
	Grid = EmptyCraftGrid();
	Grid[0] = 5;
	Grid[1] = 6;
	TestFalse(TEXT("log plus planks does not match planks"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));

	// Torch shapes: coal/charcoal above a stick.
	Grid = EmptyCraftGrid();
	Grid[0] = 1005;
	Grid[3] = 1007;
	TestTrue(TEXT("coal above stick crafts torches"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));
	TestEqual(TEXT("torch output"), Match.OutputItemID, 19);
	TestEqual(TEXT("torch count"), Match.OutputCount, 4);

	Grid[0] = 1006;
	TestTrue(TEXT("charcoal above stick crafts torches"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));
	TestEqual(TEXT("charcoal torch output"), Match.OutputItemID, 19);

	// Furnace and power-block acquisition recipes.
	Grid = EmptyCraftGrid();
	for (int32 Cell = 0; Cell < 9; ++Cell)
	{
		Grid[Cell] = (Cell == 4) ? 0 : 3;
	}
	TestTrue(TEXT("eight cobblestone craft a furnace"),
		Registry.TryMatch(Grid, ECraftStation::Table, Match));
	TestEqual(TEXT("furnace output"), Match.OutputItemID, 16);

	Grid = EmptyCraftGrid();
	for (int32 Cell = 0; Cell < 9; ++Cell)
	{
		Grid[Cell] = (Cell == 4) ? 16 : 1001;
	}
	TestTrue(TEXT("iron ring around a furnace crafts a generator"),
		Registry.TryMatch(Grid, ECraftStation::Table, Match));
	TestEqual(TEXT("generator output"), Match.OutputItemID, 28);

	Grid = EmptyCraftGrid();
	Grid[0] = 1001;
	TestTrue(TEXT("one iron ingot crafts cables"),
		Registry.TryMatch(Grid, ECraftStation::Table, Match));
	TestEqual(TEXT("cable output"), Match.OutputItemID, 31);
	TestEqual(TEXT("cable count"), Match.OutputCount, 6);

	// Grid size is validated.
	Grid.SetNum(8);
	TestFalse(TEXT("an 8-cell grid is rejected"),
		Registry.TryMatch(Grid, ECraftStation::Hand, Match));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCraftingRegistryValidationTest,
	"Lamplighter.Crafting.RegistryValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCraftingRegistryValidationTest::RunTest(const FString& Parameters)
{
	// Mirror opt-in.
	FCraftingRecipe MirrorRecipe = MakeMirrorRecipe(true);
	TArray<int32> Grid = EmptyCraftGrid();
	Grid[0] = 2;
	Grid[1] = 1;
	TArray<int32> Cells;
	TestTrue(TEXT("mirrored shape matches when allowed"),
		FCraftingRecipeRegistry::MatchRecipe(MirrorRecipe, Grid, Cells));
	TestEqual(TEXT("mirror consumes two cells"), Cells.Num(), 2);

	FCraftingRecipe NoMirrorRecipe = MakeMirrorRecipe(false);
	TestFalse(TEXT("mirrored shape is rejected by default"),
		FCraftingRecipeRegistry::MatchRecipe(NoMirrorRecipe, Grid, Cells));

	Grid = EmptyCraftGrid();
	Grid[0] = 1;
	Grid[1] = 2;
	TestTrue(TEXT("unmirrored shape matches"),
		FCraftingRecipeRegistry::MatchRecipe(NoMirrorRecipe, Grid, Cells));

	// Validation rejects malformed recipes.
	FString Error;
	TestTrue(TEXT("valid synthetic recipe passes"),
		FCraftingRecipeRegistry::ValidateRecipe(NoMirrorRecipe, Error));

	FCraftingRecipe BadOutput = NoMirrorRecipe;
	BadOutput.OutputItemID = 999999;
	TestFalse(TEXT("unknown output is rejected"),
		FCraftingRecipeRegistry::ValidateRecipe(BadOutput, Error));

	FCraftingRecipe ZeroCount = NoMirrorRecipe;
	ZeroCount.OutputCount = 0;
	TestFalse(TEXT("zero output count is rejected"),
		FCraftingRecipeRegistry::ValidateRecipe(ZeroCount, Error));

	FCraftingRecipe MissingKey = NoMirrorRecipe;
	MissingKey.Key.Reset();
	TestFalse(TEXT("missing pattern key is rejected"),
		FCraftingRecipeRegistry::ValidateRecipe(MissingKey, Error));

	FCraftingRecipe UnusedKey = NoMirrorRecipe;
	UnusedKey.Key.Add(TEXT('C'), 3);
	TestFalse(TEXT("unused key is rejected"),
		FCraftingRecipeRegistry::ValidateRecipe(UnusedKey, Error));

	FCraftingRecipe BothModes = NoMirrorRecipe;
	BothModes.bShapeless = true;
	BothModes.ShapelessItems.Add(6);
	TestFalse(TEXT("pattern plus shapeless is rejected"),
		FCraftingRecipeRegistry::ValidateRecipe(BothModes, Error));

	FCraftingRecipe EmptyPattern = NoMirrorRecipe;
	EmptyPattern.Pattern.Reset();
	TestFalse(TEXT("neither pattern nor shapeless is rejected"),
		FCraftingRecipeRegistry::ValidateRecipe(EmptyPattern, Error));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
