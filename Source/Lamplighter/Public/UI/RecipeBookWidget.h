// LAMPLIGHTER - reusable native recipe book (CRAFT-01f/g).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Crafting/CraftingRecipeRegistry.h"
#include "RecipeBookWidget.generated.h"

class UButton;
class UScrollBox;
class USizeBox;
class UTextBlock;
class UVerticalBox;
class URecipeBookWidget;

/** Per-row click proxy (UMG dynamic delegates need a UObject). */
UCLASS()
class LAMPLIGHTER_API URecipeBookProxy : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TWeakObjectPtr<URecipeBookWidget> Owner;

	FName RecipeId;

	UFUNCTION()
	void HandleClicked();
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRecipeBookRecipeChosen, FName, RecipeId);

/**
 * Scrollable recipe list for a station.
 *
 * Rows show the output icon/name and ingredient counts, craftable recipes first and brighter.
 * The optional filter hides recipes the quick slots cannot supply. Clicking a row only broadcasts
 * OnRecipeChosen; the host owns the auto-fill and the grid.
 */
UCLASS()
class LAMPLIGHTER_API URecipeBookWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Configure the station and whether the TOUT/FABRICABLES filter is shown. */
	void InitializeBook(ECraftStation InStation, bool bInShowFilter = true);

	/** Set the scroll viewport size (default 250x300). */
	void SetBookSize(const FVector2D& InSize);

	/** Re-read the quick slots and rebuild the rows. */
	void RefreshBook();

	/** True when the quick slots currently hold every ingredient of the recipe. */
	bool CanCraftRecipe(const FCraftingRecipe& Recipe) const;

	UPROPERTY(BlueprintAssignable, Category = "Crafting|RecipeBook")
	FOnRecipeBookRecipeChosen OnRecipeChosen;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	UFUNCTION()
	void HandleToggleFilter();

private:
	void BuildLayout();
	void RefreshFilterVisuals();
	FText GetIngredientSummary(const FCraftingRecipe& Recipe) const;

	ECraftStation Station = ECraftStation::Table;
	bool bShowFilter = true;
	bool bShowCraftableOnly = false;
	FVector2D BookSize = FVector2D(250.f, 300.f);

	UPROPERTY()
	TObjectPtr<UVerticalBox> RootBox;

	UPROPERTY()
	TObjectPtr<USizeBox> ScrollSizeBox;

	UPROPERTY()
	TObjectPtr<UScrollBox> RecipeScroll;

	UPROPERTY()
	TObjectPtr<UButton> FilterButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> FilterText;

	UPROPERTY()
	TObjectPtr<UTextBlock> EmptyText;

	UPROPERTY()
	TArray<TObjectPtr<URecipeBookProxy>> Proxies;
};
