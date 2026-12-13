#include "UI/RecipeBookWidget.h"

#define LOCTEXT_NAMESPACE "RecipeBookWidget"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Items/ItemRegistry.h"
#include "QuickSlotsInventorySystem.h"
#include "UI/LamplighterUIStyle.h"
#include "UI/UiKit.h"

namespace
{
	UTextBlock* MakeBookLabel(
		UWidgetTree* Tree,
		const FText& Text,
		const FSlateFontInfo& Font,
		const FLinearColor& Color)
	{
		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>();
		Label->SetText(Text);
		Label->SetFont(Font);
		Label->SetColorAndOpacity(FSlateColor(Color));
		return Label;
	}
}

void URecipeBookProxy::HandleClicked()
{
	if (Owner.IsValid())
	{
		Owner->OnRecipeChosen.Broadcast(RecipeId);
	}
}

TSharedRef<SWidget> URecipeBookWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		Initialize();
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void URecipeBookWidget::InitializeBook(const ECraftStation InStation, const bool bInShowFilter)
{
	Station = InStation;
	bShowFilter = bInShowFilter;
	if (FilterButton)
	{
		FilterButton->SetVisibility(
			bShowFilter ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (RecipeScroll)
	{
		RefreshBook();
	}
}

void URecipeBookWidget::SetBookSize(const FVector2D& InSize)
{
	BookSize = InSize;
	if (ScrollSizeBox)
	{
		ScrollSizeBox->SetWidthOverride(BookSize.X);
		ScrollSizeBox->SetHeightOverride(BookSize.Y);
	}
}

void URecipeBookWidget::BuildLayout()
{
	using namespace LamplighterUI;

	RootBox = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("RecipeBookRoot"));
	WidgetTree->RootWidget = RootBox;

	UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("RecipeBookTitleRow"));
	RootBox->AddChildToVerticalBox(TitleRow);
	if (UWidget* BookGlyph = MakeBookGlyph(WidgetTree, TEXT("RecipeBookIcon"), 16.0f))
	{
		if (UHorizontalBoxSlot* GlyphSlot = Cast<UHorizontalBoxSlot>(
			TitleRow->AddChildToHorizontalBox(BookGlyph)))
		{
			GlyphSlot->SetVerticalAlignment(VAlign_Center);
			GlyphSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		}
	}
	UTextBlock* BookTitle = MakeBookLabel(
		WidgetTree, LOCTEXT("RecipeBookTitle", "RECETTES"), MonoFont(10), Ash());
	if (UHorizontalBoxSlot* TitleSlot = Cast<UHorizontalBoxSlot>(
		TitleRow->AddChildToHorizontalBox(BookTitle)))
	{
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}

	FilterButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RecipeBookFilter"));
	FilterButton->SetStyle(MakeButtonStyle());
	UHorizontalBox* FilterRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("RecipeBookFilter_Row"));
	if (UWidget* FilterGlyph = MakeFilterGlyph(WidgetTree, TEXT("RecipeBookFilterGlyph")))
	{
		if (UHorizontalBoxSlot* GlyphSlot = Cast<UHorizontalBoxSlot>(
			FilterRow->AddChildToHorizontalBox(FilterGlyph)))
		{
			GlyphSlot->SetVerticalAlignment(VAlign_Center);
			GlyphSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
		}
	}
	FilterText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("RecipeBookFilter_Label"));
	FilterText->SetText(LOCTEXT("RecipeBookAll", "TOUT"));
	FilterText->SetFont(MonoFont(9));
	FilterText->SetColorAndOpacity(FSlateColor(Bone()));
	if (UHorizontalBoxSlot* FilterTextSlot = Cast<UHorizontalBoxSlot>(
		FilterRow->AddChildToHorizontalBox(FilterText)))
	{
		FilterTextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		FilterTextSlot->SetVerticalAlignment(VAlign_Center);
	}
	FilterButton->SetContent(FilterRow);
	FilterButton->OnClicked.AddDynamic(this, &URecipeBookWidget::HandleToggleFilter);
	if (UVerticalBoxSlot* FilterSlot = Cast<UVerticalBoxSlot>(
		RootBox->AddChildToVerticalBox(FilterButton)))
	{
		FilterSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}
	FilterButton->SetVisibility(
		bShowFilter ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

	ScrollSizeBox = WidgetTree->ConstructWidget<USizeBox>();
	ScrollSizeBox->SetWidthOverride(BookSize.X);
	ScrollSizeBox->SetHeightOverride(BookSize.Y);
	RecipeScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("RecipeBookScroll"));
	RecipeScroll->SetWidgetBarStyle(MakeScrollBarStyle());
	ScrollSizeBox->SetContent(RecipeScroll);
	if (UVerticalBoxSlot* ScrollSlot = Cast<UVerticalBoxSlot>(
		RootBox->AddChildToVerticalBox(ScrollSizeBox)))
	{
		ScrollSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	}

	// Build the first page immediately; the host refreshes it on inventory changes later.
	RefreshBook();
}

bool URecipeBookWidget::CanCraftRecipe(const FCraftingRecipe& Recipe) const
{
	TMap<int32, int32> Available;
	for (int32 SlotIndex = 0; SlotIndex < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++SlotIndex)
	{
		const FQuickSlotData QuickSlot = UQuickSlotsInventorySystem::GetQuickSlotData(SlotIndex);
		if (!QuickSlot.IsEmpty() && QuickSlot.ItemID > 0)
		{
			Available.FindOrAdd(QuickSlot.ItemID) += QuickSlot.ItemCount;
		}
	}

	for (const TPair<int32, int32>& Ingredient : Recipe.GetIngredientCounts())
	{
		if (Available.FindRef(Ingredient.Key) < Ingredient.Value)
		{
			return false;
		}
	}
	return true;
}

FText URecipeBookWidget::GetIngredientSummary(const FCraftingRecipe& Recipe) const
{
	FString Summary;
	for (const TPair<int32, int32>& Ingredient : Recipe.GetIngredientCounts())
	{
		if (!Summary.IsEmpty())
		{
			Summary += TEXT(", ");
		}
		Summary += FString::Printf(
			TEXT("%d× %s"),
			Ingredient.Value,
			*FItemRegistry::Get().GetDisplayName(Ingredient.Key).ToString());
	}
	return FText::FromString(Summary);
}

void URecipeBookWidget::RefreshFilterVisuals()
{
	if (FilterText)
	{
		FilterText->SetText(bShowCraftableOnly
			? LOCTEXT("RecipeBookCraftable", "FABRICABLES")
			: LOCTEXT("RecipeBookAll", "TOUT"));
	}
	if (FilterButton)
	{
		FilterButton->SetBackgroundColor(
			bShowCraftableOnly ? LamplighterUI::Sodium() : LamplighterUI::Raised());
	}
}

void URecipeBookWidget::HandleToggleFilter()
{
	bShowCraftableOnly = !bShowCraftableOnly;
	RefreshFilterVisuals();
	RefreshBook();
}

void URecipeBookWidget::RefreshBook()
{
	using namespace LamplighterUI;

	if (!RecipeScroll)
	{
		return;
	}

	RecipeScroll->ClearChildren();
	Proxies.Reset();
	RefreshFilterVisuals();

	struct FRecipeRow
	{
		FCraftingRecipe Recipe;
		bool bCraftable = false;
	};

	TArray<FRecipeRow> Rows;
	for (const FCraftingRecipe& Recipe : FCraftingRecipeRegistry::Get().GetRecipesForStation(Station))
	{
		FRecipeRow Row;
		Row.Recipe = Recipe;
		Row.bCraftable = CanCraftRecipe(Recipe);
		if (bShowCraftableOnly && !Row.bCraftable)
		{
			continue;
		}
		Rows.Add(Row);
	}

	Rows.Sort([](const FRecipeRow& A, const FRecipeRow& B)
	{
		if (A.bCraftable != B.bCraftable)
		{
			return A.bCraftable;
		}
		return A.Recipe.Id.ToString() < B.Recipe.Id.ToString();
	});

	if (Rows.Num() == 0)
	{
		RecipeScroll->AddChild(MakeBookLabel(
			WidgetTree, LOCTEXT("RecipeBookEmpty", "AUCUNE RECETTE"), MonoFont(10), Ash()));
		return;
	}

	for (const FRecipeRow& Row : Rows)
	{
		UButton* RowButton = WidgetTree->ConstructWidget<UButton>();
		RowButton->SetStyle(MakeButtonStyle());
		RowButton->SetBackgroundColor(FLinearColor::White);

		UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>();
		RowButton->AddChild(Content);

		USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>();
		IconBox->SetWidthOverride(24.f);
		IconBox->SetHeightOverride(24.f);
		UImage* Icon = WidgetTree->ConstructWidget<UImage>();
		if (UTexture2D* Texture = FItemRegistry::Get().GetIcon(Row.Recipe.OutputItemID))
		{
			Icon->SetBrushFromTexture(Texture, false);
		}
		Icon->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, Row.bCraftable ? 1.f : 0.35f));
		IconBox->SetContent(Icon);
		if (UHorizontalBoxSlot* IconSlot = Cast<UHorizontalBoxSlot>(
			Content->AddChildToHorizontalBox(IconBox)))
		{
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		}

		UVerticalBox* TextColumn = WidgetTree->ConstructWidget<UVerticalBox>();
		TextColumn->AddChildToVerticalBox(MakeBookLabel(
			WidgetTree,
			FText::FromString(FString::Printf(
				TEXT("%s  ×%d"),
				*FItemRegistry::Get().GetDisplayName(Row.Recipe.OutputItemID).ToString(),
				Row.Recipe.OutputCount)),
			MonoFont(10),
			Row.bCraftable ? Bone() : Ash()));
		UTextBlock* Ingredients = MakeBookLabel(
			WidgetTree, GetIngredientSummary(Row.Recipe), MonoFont(8), Ash());
		Ingredients->SetAutoWrapText(true);
		TextColumn->AddChildToVerticalBox(Ingredients);
		if (UHorizontalBoxSlot* TextSlot = Cast<UHorizontalBoxSlot>(
			Content->AddChildToHorizontalBox(TextColumn)))
		{
			TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}

		URecipeBookProxy* Proxy = NewObject<URecipeBookProxy>(this);
		Proxy->Owner = this;
		Proxy->RecipeId = Row.Recipe.Id;
		Proxies.Add(Proxy);
		RowButton->OnClicked.AddDynamic(Proxy, &URecipeBookProxy::HandleClicked);

		RecipeScroll->AddChild(RowButton);
		if (UWidget* Added = RecipeScroll->GetChildAt(RecipeScroll->GetChildrenCount() - 1))
		{
			if (UScrollBoxSlot* ScrollRow = Cast<UScrollBoxSlot>(Added->Slot))
			{
				ScrollRow->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE
