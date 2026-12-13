#include "UI/CraftingWidget.h"

#define LOCTEXT_NAMESPACE "CraftingWidget"

#include "Blueprint/WidgetTree.h"
#include "BlockItemPickup.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "Items/ItemRegistry.h"
#include "QuickSlotsInventorySystem.h"
#include "UI/LamplighterUIStyle.h"
#include "WorldGenerator.h"

namespace
{
	constexpr int32 CraftGridCells = 9;
	constexpr float CraftSlotPixels = 56.0f;
	constexpr float DragThresholdPixels = 6.0f;

	FText CellCountText(const int32 Count)
	{
		return Count > 1
			? FText::FromString(FString::Printf(TEXT("×%d"), Count))
			: FText::GetEmpty();
	}

	UTextBlock* MakeLabel(
		UWidgetTree* Tree,
		const FName& Name,
		const FText& Text,
		const FSlateFontInfo& Font,
		const FLinearColor& Color)
	{
		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Label->SetText(Text);
		Label->SetFont(Font);
		Label->SetColorAndOpacity(FSlateColor(Color));
		return Label;
	}

	FLinearColor SlotHoverColor()
	{
		return LamplighterUI::Raised() * 0.65f + LamplighterUI::Sodium() * 0.35f;
	}

	FLinearColor SlotPressedColor()
	{
		return LamplighterUI::Raised() * 0.45f + LamplighterUI::Sodium() * 0.55f;
	}
}

// ============================ recipe book rows ============================

void UCraftingRecipeProxy::HandleClicked()
{
	if (Owner.IsValid())
	{
		Owner->SelectRecipe(RecipeId);
	}
}

// ============================ UCraftSlotWidget ============================

void UCraftSlotWidget::Setup(
	UCraftingWidget* InOwner,
	const int32 InIndex,
	const bool bInInventorySlot,
	const int32 InItemID,
	const int32 InItemCount)
{
	Owner = InOwner;
	Index = InIndex;
	bInventorySlot = bInInventorySlot;
	ItemID = InItemID;
	ItemCount = InItemCount;
	SetVisibility(ESlateVisibility::Visible);
}

TSharedRef<SWidget> UCraftSlotWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		Initialize();
	}

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		using namespace LamplighterUI;

		Frame = WidgetTree->ConstructWidget<UBorder>(
			UBorder::StaticClass(), TEXT("SlotFrame"));
		Frame->SetBrushColor(Raised());
		Frame->SetPadding(FMargin(2.f));

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>();
		Overlay->SetVisibility(ESlateVisibility::HitTestInvisible);
		Frame->SetContent(Overlay);

		if (ItemID > 0 && ItemCount > 0)
		{
			UImage* Icon = WidgetTree->ConstructWidget<UImage>();
			if (UTexture2D* Texture = FItemRegistry::Get().GetIcon(ItemID))
			{
				Icon->SetBrushFromTexture(Texture, false);
			}
			Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
			USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
			IconSize->SetWidthOverride(32.f);
			IconSize->SetHeightOverride(32.f);
			IconSize->SetContent(Icon);
			if (UOverlaySlot* IconSlot = Overlay->AddChildToOverlay(IconSize))
			{
				IconSlot->SetHorizontalAlignment(HAlign_Center);
				IconSlot->SetVerticalAlignment(VAlign_Center);
			}

			if (ItemCount > 1)
			{
				UTextBlock* CountText = WidgetTree->ConstructWidget<UTextBlock>();
				CountText->SetText(CellCountText(ItemCount));
				CountText->SetFont(MonoFont(10));
				CountText->SetColorAndOpacity(FSlateColor(Sodium()));
				CountText->SetJustification(ETextJustify::Right);
				CountText->SetVisibility(ESlateVisibility::HitTestInvisible);
				if (UOverlaySlot* CountSlot = Overlay->AddChildToOverlay(CountText))
				{
					CountSlot->SetHorizontalAlignment(HAlign_Right);
					CountSlot->SetVerticalAlignment(VAlign_Bottom);
					CountSlot->SetPadding(FMargin(0.f, 0.f, 4.f, 2.f));
				}
			}
		}
		else
		{
			UTextBlock* EmptyMark = WidgetTree->ConstructWidget<UTextBlock>();
			EmptyMark->SetText(FText::FromString(TEXT("·")));
			EmptyMark->SetFont(MonoFont(18));
			EmptyMark->SetColorAndOpacity(FSlateColor(Ash()));
			EmptyMark->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UOverlaySlot* EmptySlot = Overlay->AddChildToOverlay(EmptyMark))
			{
				EmptySlot->SetHorizontalAlignment(HAlign_Center);
				EmptySlot->SetVerticalAlignment(VAlign_Center);
			}
		}

		WidgetTree->RootWidget = Frame;
	}

	return Super::RebuildWidget();
}

void UCraftSlotWidget::ApplyBackground(const bool bHovered)
{
	if (Frame)
	{
		Frame->SetBrushColor(bHovered ? SlotHoverColor() : LamplighterUI::Raised());
	}
}

FReply UCraftSlotWidget::NativeOnMouseButtonDown(
	const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (Owner.IsValid())
		{
			Owner->HandleSlotRightClicked(Index, bInventorySlot);
		}
		return FReply::Handled();
	}

	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}

	bPressed = true;
	bDragging = false;
	PressScreenPosition = MouseEvent.GetScreenSpacePosition();
	if (Frame)
	{
		Frame->SetBrushColor(SlotPressedColor());
	}
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UCraftSlotWidget::NativeOnMouseMove(
	const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bPressed)
	{
		return FReply::Unhandled();
	}

	if (!bDragging
		&& FVector2D::Distance(PressScreenPosition, MouseEvent.GetScreenSpacePosition())
			> DragThresholdPixels)
	{
		bDragging = true;
		if (Owner.IsValid())
		{
			Owner->BeginDragFromSlot(Index, bInventorySlot);
		}
	}

	if (bDragging && Owner.IsValid())
	{
		Owner->UpdateDrag(MouseEvent.GetScreenSpacePosition());
	}
	return FReply::Handled();
}

FReply UCraftSlotWidget::NativeOnMouseButtonUp(
	const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed)
	{
		return FReply::Unhandled();
	}

	bPressed = false;
	ApplyBackground(true);
	if (bDragging)
	{
		bDragging = false;
		if (Owner.IsValid())
		{
			Owner->EndDrag(MouseEvent.GetScreenSpacePosition());
		}
	}
	else if (Owner.IsValid())
	{
		Owner->HandleSlotClicked(Index, bInventorySlot);
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void UCraftSlotWidget::NativeOnMouseEnter(
	const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bPressed)
	{
		ApplyBackground(true);
	}
}

void UCraftSlotWidget::NativeOnMouseLeave(const FPointerEvent& MouseEvent)
{
	if (!bPressed)
	{
		ApplyBackground(false);
	}
}

// ============================= UCraftingWidget ===========================

TSharedRef<SWidget> UCraftingWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		GridCells.Init(FGridCell(), CraftGridCells);
		BuildLayout();
		BuildDragGhost();
	}
	return Super::RebuildWidget();
}

void UCraftingWidget::BuildLayout()
{
	using namespace LamplighterUI;

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	UBorder* Scrim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Scrim"));
	Scrim->SetBrushColor(FLinearColor(0.043f, 0.055f, 0.067f, 0.55f));
	if (UCanvasPanelSlot* ScrimSlot = RootCanvas->AddChildToCanvas(Scrim))
	{
		ScrimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ScrimSlot->SetOffsets(FMargin(0.f));
	}

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
	Panel->SetBrushColor(Surface());
	Panel->SetPadding(FMargin(30.f, 24.f));
	if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(Panel))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetAutoSize(true);
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PanelBox"));
	Panel->SetContent(Box);

	USizeBox* RailSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RailSize"));
	RailSize->SetHeightOverride(2.f);
	UBorder* Rail = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Rail"));
	Rail->SetBrushColor(Sodium());
	RailSize->SetContent(Rail);
	Box->AddChildToVerticalBox(RailSize);

	UTextBlock* Kicker = MakeLabel(
		WidgetTree, TEXT("Kicker"), LOCTEXT("CraftKicker", "ATELIER"), MonoFont(10), Ash());
	if (UVerticalBoxSlot* KickerSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Kicker)))
	{
		KickerSlot->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));
	}

	UTextBlock* Title = MakeLabel(
		WidgetTree, TEXT("Title"), LOCTEXT("CraftTitle", "ÉTABLI"), DisplayFont(26, 36), Bone());
	Box->AddChildToVerticalBox(Title);

	UTextBlock* Subtitle = MakeLabel(
		WidgetTree,
		TEXT("Subtitle"),
		LOCTEXT("CraftSubtitle", "GRIS 3×3 — RECETTES"),
		MonoFont(10),
		Ash());
	if (UVerticalBoxSlot* SubtitleSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Subtitle)))
	{
		SubtitleSlot->SetPadding(FMargin(0.f, 2.f, 0.f, 12.f));
	}

	UHorizontalBox* MainRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("MainRow"));
	Box->AddChildToVerticalBox(MainRow);

	BuildRecipeBook(MainRow);

	UVerticalBox* GridColumn = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("GridColumn"));
	if (UHorizontalBoxSlot* GridColumnSlot = Cast<UHorizontalBoxSlot>(MainRow->AddChildToHorizontalBox(GridColumn)))
	{
		GridColumnSlot->SetPadding(FMargin(0.f, 0.f, 26.f, 0.f));
		GridColumnSlot->SetVerticalAlignment(VAlign_Top);
	}

	GridColumn->AddChildToVerticalBox(MakeLabel(
		WidgetTree, TEXT("GridLabel"), LOCTEXT("CraftGrid", "GRILLE"), MonoFont(10), Ash()));

	GridBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("GridBox"));
	if (UVerticalBoxSlot* GridBoxSlot = Cast<UVerticalBoxSlot>(GridColumn->AddChildToVerticalBox(GridBox)))
	{
		GridBoxSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	UVerticalBox* OutputColumn = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("OutputColumn"));
	if (UHorizontalBoxSlot* OutputColumnSlot = Cast<UHorizontalBoxSlot>(MainRow->AddChildToHorizontalBox(OutputColumn)))
	{
		OutputColumnSlot->SetVerticalAlignment(VAlign_Top);
	}

	OutputColumn->AddChildToVerticalBox(MakeLabel(
		WidgetTree, TEXT("OutputLabel"), LOCTEXT("CraftOutput", "SORTIE"), MonoFont(10), Ash()));

	USizeBox* OutputSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("OutputSize"));
	OutputSize->SetWidthOverride(58.f);
	OutputSize->SetHeightOverride(58.f);
	OutputIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("OutputIcon"));
	OutputIcon->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.25f));
	OutputSize->SetContent(OutputIcon);
	if (UVerticalBoxSlot* OutputSizeSlot = Cast<UVerticalBoxSlot>(OutputColumn->AddChildToVerticalBox(OutputSize)))
	{
		OutputSizeSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 4.f));
	}

	OutputText = MakeLabel(
		WidgetTree, TEXT("OutputText"), FText::FromString(TEXT("—")), MonoFont(11), Bone());
	OutputColumn->AddChildToVerticalBox(OutputText);

	CraftButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CraftButton"));
	CraftButton->SetBackgroundColor(Raised());
	UTextBlock* CraftLabel = MakeLabel(
		WidgetTree, TEXT("CraftLabel"), LOCTEXT("CraftButton", "FABRIQUER"), MonoFont(11), Bone());
	CraftButton->AddChild(CraftLabel);
	CraftButton->OnClicked.AddDynamic(this, &UCraftingWidget::HandleCraft);
	if (UVerticalBoxSlot* CraftSlot = Cast<UVerticalBoxSlot>(OutputColumn->AddChildToVerticalBox(CraftButton)))
	{
		CraftSlot->SetPadding(FMargin(0.f, 14.f, 0.f, 0.f));
	}

	UTextBlock* InventoryLabel = MakeLabel(
		WidgetTree, TEXT("InventoryLabel"), LOCTEXT("CraftInventory", "INVENTAIRE"), MonoFont(10), Ash());
	if (UVerticalBoxSlot* InventoryLabelSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(InventoryLabel)))
	{
		InventoryLabelSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	InventoryBox = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("InventoryBox"));
	if (UVerticalBoxSlot* InventoryBoxSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(InventoryBox)))
	{
		InventoryBoxSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	StatusText = MakeLabel(
		WidgetTree,
		TEXT("Status"),
		LOCTEXT("CraftHint", "CLIQUEZ OU GLISSEZ UN OBJET"),
		MonoFont(10),
		Ash());
	if (UVerticalBoxSlot* StatusSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(StatusText)))
	{
		StatusSlot->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
	}

	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("Buttons"));
	if (UVerticalBoxSlot* ButtonsSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Buttons)))
	{
		ButtonsSlot->SetPadding(FMargin(0.f, 14.f, 0.f, 0.f));
	}

	UButton* ClearButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ClearButton"));
	ClearButton->SetBackgroundColor(Raised());
	UTextBlock* ClearLabel = MakeLabel(
		WidgetTree, TEXT("ClearLabel"), LOCTEXT("CraftClear", "VIDER"), MonoFont(11), Bone());
	ClearButton->AddChild(ClearLabel);
	ClearButton->OnClicked.AddDynamic(this, &UCraftingWidget::HandleClear);
	if (UHorizontalBoxSlot* ClearSlot = Cast<UHorizontalBoxSlot>(Buttons->AddChildToHorizontalBox(ClearButton)))
	{
		ClearSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
	}

	UButton* CloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CloseButton"));
	CloseButton->SetBackgroundColor(Raised());
	UTextBlock* CloseLabel = MakeLabel(
		WidgetTree, TEXT("CloseLabel"), LOCTEXT("CraftClose", "FERMER"), MonoFont(11), Bone());
	CloseButton->AddChild(CloseLabel);
	CloseButton->OnClicked.AddDynamic(this, &UCraftingWidget::HandleClose);
	Buttons->AddChildToHorizontalBox(CloseButton);
}

void UCraftingWidget::BuildRecipeBook(UHorizontalBox* MainRow)
{
	using namespace LamplighterUI;

	UVerticalBox* BookColumn = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("RecipeBookColumn"));
	if (UHorizontalBoxSlot* BookSlot = Cast<UHorizontalBoxSlot>(MainRow->AddChildToHorizontalBox(BookColumn)))
	{
		BookSlot->SetPadding(FMargin(0.f, 0.f, 22.f, 0.f));
		BookSlot->SetVerticalAlignment(VAlign_Top);
	}

	BookColumn->AddChildToVerticalBox(MakeLabel(
		WidgetTree, TEXT("RecipeBookLabel"), LOCTEXT("CraftBook", "RECETTES"), MonoFont(10), Ash()));

	RecipeFilterButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(), TEXT("RecipeFilterButton"));
	RecipeFilterButton->SetBackgroundColor(Raised());
	RecipeFilterText = MakeLabel(
		WidgetTree, NAME_None, LOCTEXT("CraftFilterAll", "TOUT"), MonoFont(9), Bone());
	RecipeFilterButton->AddChild(RecipeFilterText);
	RecipeFilterButton->OnClicked.AddDynamic(this, &UCraftingWidget::HandleToggleRecipeFilter);
	if (UVerticalBoxSlot* FilterSlot = Cast<UVerticalBoxSlot>(BookColumn->AddChildToVerticalBox(RecipeFilterButton)))
	{
		FilterSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	USizeBox* ScrollSize = WidgetTree->ConstructWidget<USizeBox>();
	ScrollSize->SetWidthOverride(250.f);
	ScrollSize->SetHeightOverride(300.f);
	RecipeScroll = WidgetTree->ConstructWidget<UScrollBox>(
		UScrollBox::StaticClass(), TEXT("RecipeScroll"));
	ScrollSize->SetContent(RecipeScroll);
	if (UVerticalBoxSlot* ScrollSlot = Cast<UVerticalBoxSlot>(BookColumn->AddChildToVerticalBox(ScrollSize)))
	{
		ScrollSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	}
}

bool UCraftingWidget::CanCraftRecipe(const FCraftingRecipe& Recipe) const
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
		const int32 Have = Available.FindRef(Ingredient.Key);
		if (Have < Ingredient.Value)
		{
			return false;
		}
	}
	return true;
}

FText UCraftingWidget::GetIngredientSummary(const FCraftingRecipe& Recipe) const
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

void UCraftingWidget::RefreshRecipeBook()
{
	using namespace LamplighterUI;

	if (!RecipeScroll)
	{
		return;
	}

	RecipeScroll->ClearChildren();
	RecipeProxies.Reset();

	if (RecipeFilterText)
	{
		RecipeFilterText->SetText(bShowCraftableOnly
			? LOCTEXT("CraftFilterCraftable", "FABRICABLES")
			: LOCTEXT("CraftFilterAll", "TOUT"));
	}
	if (RecipeFilterButton)
	{
		RecipeFilterButton->SetBackgroundColor(bShowCraftableOnly ? Sodium() : Raised());
	}

	struct FRecipeRow
	{
		FCraftingRecipe Recipe;
		bool bCraftable = false;
	};

	TArray<FRecipeRow> Rows;
	for (const FCraftingRecipe& Recipe : FCraftingRecipeRegistry::Get().GetRecipesForStation(
		ECraftStation::Table))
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
		RecipeScroll->AddChild(MakeLabel(
			WidgetTree,
			NAME_None,
			LOCTEXT("CraftNoRows", "AUCUNE RECETTE"),
			MonoFont(10),
			Ash()));
		return;
	}

	for (const FRecipeRow& Row : Rows)
	{
		UButton* RowButton = WidgetTree->ConstructWidget<UButton>();
		RowButton->SetBackgroundColor(Row.bCraftable ? Raised() : Surface());

		UHorizontalBox* Content = WidgetTree->ConstructWidget<UHorizontalBox>();
		RowButton->AddChild(Content);

		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
		IconSize->SetWidthOverride(24.f);
		IconSize->SetHeightOverride(24.f);
		UImage* Icon = WidgetTree->ConstructWidget<UImage>();
		if (UTexture2D* Texture = FItemRegistry::Get().GetIcon(Row.Recipe.OutputItemID))
		{
			Icon->SetBrushFromTexture(Texture, false);
		}
		Icon->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, Row.bCraftable ? 1.f : 0.35f));
		IconSize->SetContent(Icon);
		if (UHorizontalBoxSlot* IconSlot = Cast<UHorizontalBoxSlot>(Content->AddChildToHorizontalBox(IconSize)))
		{
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		}

		UVerticalBox* TextColumn = WidgetTree->ConstructWidget<UVerticalBox>();
		UTextBlock* Name = MakeLabel(
			WidgetTree,
			NAME_None,
			FText::FromString(FString::Printf(
				TEXT("%s  ×%d"),
				*FItemRegistry::Get().GetDisplayName(Row.Recipe.OutputItemID).ToString(),
				Row.Recipe.OutputCount)),
			MonoFont(10),
			Row.bCraftable ? Bone() : Ash());
		TextColumn->AddChildToVerticalBox(Name);
		UTextBlock* Ingredients = MakeLabel(
			WidgetTree, NAME_None, GetIngredientSummary(Row.Recipe), MonoFont(8), Ash());
		Ingredients->SetAutoWrapText(true);
		TextColumn->AddChildToVerticalBox(Ingredients);
		if (UHorizontalBoxSlot* TextSlot = Cast<UHorizontalBoxSlot>(Content->AddChildToHorizontalBox(TextColumn)))
		{
			TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}

		UCraftingRecipeProxy* Proxy = NewObject<UCraftingRecipeProxy>(this);
		Proxy->Owner = this;
		Proxy->RecipeId = Row.Recipe.Id;
		RecipeProxies.Add(Proxy);
		RowButton->OnClicked.AddDynamic(Proxy, &UCraftingRecipeProxy::HandleClicked);

		RecipeScroll->AddChild(RowButton);
		if (UScrollBoxSlot* ScrollRow = Cast<UScrollBoxSlot>(RecipeScroll->GetChildAt(RecipeScroll->GetChildrenCount() - 1)->Slot))
		{
			ScrollRow->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		}
	}
}

void UCraftingWidget::HandleToggleRecipeFilter()
{
	bShowCraftableOnly = !bShowCraftableOnly;
	RefreshRecipeBook();
}

void UCraftingWidget::SelectRecipe(const FName RecipeId)
{
	const FCraftingRecipe* Recipe = FCraftingRecipeRegistry::Get().FindById(RecipeId);
	if (!Recipe)
	{
		return;
	}

	// Returning the grid first makes the craftable check see the materials it gave back.
	ReturnAllGridItems();
	if (!CanCraftRecipe(*Recipe))
	{
		if (StatusText)
		{
			StatusText->SetText(LOCTEXT("CraftMissingIngredients", "INGRÉDIENTS MANQUANTS"));
		}
		RefreshAll();
		return;
	}

	if (GridCells.Num() != CraftGridCells)
	{
		GridCells.Init(FGridCell(), CraftGridCells);
	}

	bool bFailed = false;
	auto PlaceIngredient = [this, &bFailed](const int32 CellIndex, const int32 ItemID)
	{
		if (bFailed || !GridCells.IsValidIndex(CellIndex))
		{
			return;
		}
		if (!TakeFromInventory(ItemID, 1))
		{
			bFailed = true;
			return;
		}
		GridCells[CellIndex].ItemID = ItemID;
		GridCells[CellIndex].Count = 1;
	};

	if (Recipe->bShapeless)
	{
		int32 NextCell = 0;
		for (const TPair<int32, int32>& Ingredient : Recipe->GetIngredientCounts())
		{
			for (int32 Count = 0; Count < Ingredient.Value; ++Count)
			{
				PlaceIngredient(NextCell, Ingredient.Key);
				++NextCell;
			}
		}
	}
	else
	{
		TArray<FString> Pattern;
		FCraftingRecipeRegistry::GetTrimmedPattern(Recipe->Pattern, Pattern);
		for (int32 Row = 0; Row < Pattern.Num(); ++Row)
		{
			for (int32 Column = 0; Column < Pattern[Row].Len(); ++Column)
			{
				const TCHAR Character = Pattern[Row][Column];
				if (Character == TEXT(' ') || Character == TEXT('\t'))
				{
					continue;
				}
				if (const int32* ItemID = Recipe->Key.Find(Character))
				{
					PlaceIngredient(Row * 3 + Column, *ItemID);
				}
			}
		}
	}

	if (bFailed)
	{
		ReturnAllGridItems();
		if (StatusText)
		{
			StatusText->SetText(LOCTEXT("CraftFillFailed", "INGRÉDIENTS INDISPONIBLES"));
		}
	}
	else if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(
			TEXT("RECETTE PLACÉE : %s"),
			*FItemRegistry::Get().GetDisplayName(Recipe->OutputItemID).ToString())));
	}
	RefreshAll();
}

void UCraftingWidget::BuildDragGhost()
{
	using namespace LamplighterUI;

	DragGhost = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DragGhost"));
	DragGhost->SetBrushColor(Surface());
	DragGhost->SetPadding(FMargin(4.f));
	DragGhost->SetVisibility(ESlateVisibility::Collapsed);

	UOverlay* GhostOverlay = WidgetTree->ConstructWidget<UOverlay>();
	GhostOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);
	DragGhost->SetContent(GhostOverlay);

	USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
	IconSize->SetWidthOverride(34.f);
	IconSize->SetHeightOverride(34.f);
	DragGhostIcon = WidgetTree->ConstructWidget<UImage>();
	if (UOverlaySlot* IconSlot = GhostOverlay->AddChildToOverlay(IconSize))
	{
		IconSlot->SetHorizontalAlignment(HAlign_Center);
		IconSlot->SetVerticalAlignment(VAlign_Center);
	}
	IconSize->SetContent(DragGhostIcon);

	DragGhostCount = MakeLabel(WidgetTree, NAME_None, FText::GetEmpty(), MonoFont(10), Sodium());
	DragGhostCount->SetShadowOffset(FVector2D(1.f, 1.f));
	DragGhostCount->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
	if (UOverlaySlot* CountSlot = GhostOverlay->AddChildToOverlay(DragGhostCount))
	{
		CountSlot->SetHorizontalAlignment(HAlign_Right);
		CountSlot->SetVerticalAlignment(VAlign_Bottom);
	}

	if (UCanvasPanelSlot* GhostSlot = RootCanvas->AddChildToCanvas(DragGhost))
	{
		GhostSlot->SetSize(FVector2D(52.f, 52.f));
		GhostSlot->SetAutoSize(false);
		GhostSlot->SetZOrder(100);
	}
}

UCraftSlotWidget* UCraftingWidget::MakeSlotWidget(
	const int32 Index,
	const bool bInventorySlot,
	const FGridCell& Cell)
{
	UCraftSlotWidget* CellWidget = WidgetTree->ConstructWidget<UCraftSlotWidget>();
	CellWidget->Setup(this, Index, bInventorySlot, Cell.ItemID, Cell.Count);

	if (bInventorySlot)
	{
		InventorySlots.Add(CellWidget);
	}
	else
	{
		GridSlots.Add(CellWidget);
	}
	return CellWidget;
}

void UCraftingWidget::AddSlotToRow(
	UHorizontalBox* Row,
	const int32 Index,
	const bool bInventorySlot,
	const FGridCell& Cell)
{
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(CraftSlotPixels);
	Size->SetHeightOverride(CraftSlotPixels);
	Size->SetContent(MakeSlotWidget(Index, bInventorySlot, Cell));
	if (UHorizontalBoxSlot* SizeSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(Size)))
	{
		SizeSlot->SetPadding(FMargin(2.f));
	}
}

void UCraftingWidget::RefreshGrid()
{
	if (!GridBox)
	{
		return;
	}

	GridBox->ClearChildren();
	GridSlots.Reset();
	for (int32 RowIndex = 0; RowIndex < 3; ++RowIndex)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		for (int32 ColumnIndex = 0; ColumnIndex < 3; ++ColumnIndex)
		{
			const int32 CellIndex = RowIndex * 3 + ColumnIndex;
			AddSlotToRow(Row, CellIndex, false, GridCells[CellIndex]);
		}
		GridBox->AddChildToVerticalBox(Row);
	}
}

void UCraftingWidget::RefreshInventory()
{
	if (!InventoryBox)
	{
		return;
	}

	InventoryBox->ClearChildren();
	InventorySlots.Reset();
	for (int32 SlotIndex = 0; SlotIndex < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++SlotIndex)
	{
		const FQuickSlotData QuickSlot = UQuickSlotsInventorySystem::GetQuickSlotData(SlotIndex);
		FGridCell Cell;
		Cell.ItemID = QuickSlot.ItemID;
		Cell.Count = QuickSlot.ItemCount;
		AddSlotToRow(InventoryBox, SlotIndex, true, Cell);
	}
}

void UCraftingWidget::RefreshOutput()
{
	using namespace LamplighterUI;

	FCraftingMatch Match;
	const bool bMatched = BuildMatch(Match);
	if (OutputIcon)
	{
		if (bMatched)
		{
			UTexture2D* Texture = FItemRegistry::Get().GetIcon(Match.OutputItemID);
			if (Texture)
			{
				OutputIcon->SetBrushFromTexture(Texture, false);
				OutputIcon->SetColorAndOpacity(FLinearColor::White);
			}
		}
		else
		{
			OutputIcon->SetBrush(FSlateBrush());
			OutputIcon->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.25f));
		}
	}

	if (OutputText)
	{
		OutputText->SetText(bMatched
			? FText::FromString(FString::Printf(
				TEXT("%s  ×%d"),
				*FItemRegistry::Get().GetDisplayName(Match.OutputItemID).ToString(),
				Match.OutputCount))
			: FText::FromString(TEXT("—")));
		OutputText->SetColorAndOpacity(FSlateColor(bMatched ? Bone() : Ash()));
	}

	if (CraftButton)
	{
		CraftButton->SetIsEnabled(bMatched);
	}
}

void UCraftingWidget::RefreshAll()
{
	if (DragState.bActive)
	{
		return;
	}

	// Destroy the old widgets before rebuilding both grids.
	if (GridBox)
	{
		GridBox->ClearChildren();
	}
	if (InventoryBox)
	{
		InventoryBox->ClearChildren();
	}
	if (GridCells.Num() != CraftGridCells)
	{
		GridCells.Init(FGridCell(), CraftGridCells);
	}
	RefreshGrid();
	RefreshInventory();
	RefreshOutput();
	RefreshRecipeBook();
	LastInventorySignature = ComputeInventorySignature();
}

uint32 UCraftingWidget::ComputeInventorySignature() const
{
	uint32 Hash = 2166136261u;
	for (int32 SlotIndex = 0; SlotIndex < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++SlotIndex)
	{
		const FQuickSlotData QuickSlot = UQuickSlotsInventorySystem::GetQuickSlotData(SlotIndex);
		Hash = (Hash ^ static_cast<uint32>(QuickSlot.ItemID)) * 16777619u;
		Hash = (Hash ^ static_cast<uint32>(QuickSlot.ItemCount)) * 16777619u;
	}
	return Hash;
}

bool UCraftingWidget::BuildMatch(FCraftingMatch& OutMatch) const
{
	TArray<int32> ItemIDs;
	ItemIDs.SetNum(CraftGridCells);
	for (int32 Index = 0; Index < CraftGridCells; ++Index)
	{
		ItemIDs[Index] = GridCells.IsValidIndex(Index) ? GridCells[Index].ItemID : 0;
	}
	return FCraftingRecipeRegistry::Get().TryMatch(ItemIDs, ECraftStation::Table, OutMatch);
}

bool UCraftingWidget::HasCraftableRecipe() const
{
	FCraftingMatch Match;
	return BuildMatch(Match);
}

bool UCraftingWidget::PlaceItemInGrid(
	const int32 CellIndex,
	const int32 ItemID,
	const int32 Count)
{
	if (!GridCells.IsValidIndex(CellIndex) || ItemID <= 0 || Count <= 0)
	{
		return false;
	}

	FGridCell& Cell = GridCells[CellIndex];
	if (!Cell.IsEmpty() && Cell.ItemID != ItemID)
	{
		return false;
	}
	if (!TakeFromInventory(ItemID, Count))
	{
		return false;
	}

	if (Cell.IsEmpty())
	{
		Cell.ItemID = ItemID;
		Cell.Count = 0;
	}
	Cell.Count += Count;
	RefreshAll();
	return true;
}

bool UCraftingWidget::TakeFromInventory(const int32 ItemID, const int32 Count)
{
	AActor* Pawn = GetOwningPlayerPawn();
	if (!Pawn || ItemID <= 0 || Count <= 0)
	{
		return false;
	}
	const int32 Removed = UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById(
		Pawn, ItemID, Count);
	return Removed >= Count;
}

bool UCraftingWidget::TakeFromInventorySlot(
	const int32 SlotIndex, const int32 ItemID, const int32 Count)
{
	AActor* Pawn = GetOwningPlayerPawn();
	if (!Pawn || ItemID <= 0 || Count <= 0)
	{
		return false;
	}
	const int32 Removed = UQuickSlotsInventorySystem::RemoveItemFromPlayerInventorySlot(
		Pawn, SlotIndex, ItemID, Count);
	return Removed >= Count;
}

void UCraftingWidget::SpawnOverflow(const int32 ItemID, const int32 Count)
{
	UWorld* World = GetWorld();
	APawn* Pawn = GetOwningPlayerPawn();
	if (!World || !Pawn || ItemID <= 0 || Count <= 0)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector SpawnLocation = Pawn->GetActorLocation()
		+ Pawn->GetActorForwardVector() * 90.0f
		+ FVector(0.0f, 0.0f, 40.0f);
	if (ABlockItemPickup* Pickup = World->SpawnActor<ABlockItemPickup>(
		ABlockItemPickup::StaticClass(), SpawnLocation, FRotator::ZeroRotator, SpawnParams))
	{
		Pickup->InitializePickupById(ItemID, Count);
	}
}

void UCraftingWidget::GrantOutput(const int32 ItemID, const int32 Count)
{
	AActor* Pawn = GetOwningPlayerPawn();
	if (!Pawn || ItemID <= 0 || Count <= 0)
	{
		return;
	}

	int32 Remaining = 0;
	UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, ItemID, Count, Remaining);
	if (Remaining > 0)
	{
		SpawnOverflow(ItemID, Remaining);
	}
}

void UCraftingWidget::ReturnGridCell(const int32 Index)
{
	if (!GridCells.IsValidIndex(Index) || GridCells[Index].IsEmpty())
	{
		return;
	}

	const FGridCell Cell = GridCells[Index];
	GridCells[Index] = FGridCell();
	GrantOutput(Cell.ItemID, Cell.Count);
}

void UCraftingWidget::ReturnAllGridItems()
{
	for (int32 Index = 0; Index < GridCells.Num(); ++Index)
	{
		ReturnGridCell(Index);
	}
}

void UCraftingWidget::HandleSlotClicked(const int32 Index, const bool bInventorySlot)
{
	if (bInventorySlot)
	{
		const FQuickSlotData QuickSlot = UQuickSlotsInventorySystem::GetQuickSlotData(Index);
		if (QuickSlot.IsEmpty())
		{
			return;
		}

		int32 EmptyCell = INDEX_NONE;
		for (int32 CellIndex = 0; CellIndex < GridCells.Num(); ++CellIndex)
		{
			if (GridCells[CellIndex].IsEmpty())
			{
				EmptyCell = CellIndex;
				break;
			}
		}
		if (EmptyCell == INDEX_NONE)
		{
			if (StatusText)
			{
				StatusText->SetText(LOCTEXT("CraftGridFull", "GRILLE PLEINE"));
			}
			return;
		}

		if (!TakeFromInventorySlot(Index, QuickSlot.ItemID, 1))
		{
			if (StatusText)
			{
				StatusText->SetText(LOCTEXT("CraftTakeFailed", "OBJET INDISPONIBLE"));
			}
			return;
		}

		GridCells[EmptyCell].ItemID = QuickSlot.ItemID;
		GridCells[EmptyCell].Count = 1;
		if (StatusText)
		{
			StatusText->SetText(LOCTEXT("CraftPlaced", "OBJET PLACÉ"));
		}
		RefreshAll();
		return;
	}

	if (!GridCells.IsValidIndex(Index) || GridCells[Index].IsEmpty())
	{
		return;
	}

	ReturnGridCell(Index);
	if (StatusText)
	{
		StatusText->SetText(LOCTEXT("CraftReturned", "OBJET RENDU"));
	}
	RefreshAll();
}

void UCraftingWidget::HandleSlotRightClicked(const int32 Index, const bool bInventorySlot)
{
	if (bInventorySlot)
	{
		const FQuickSlotData QuickSlot = UQuickSlotsInventorySystem::GetQuickSlotData(Index);
		if (QuickSlot.IsEmpty())
		{
			return;
		}

		int32 TargetCell = INDEX_NONE;
		for (int32 CellIndex = 0; CellIndex < GridCells.Num(); ++CellIndex)
		{
			if (GridCells[CellIndex].IsEmpty())
			{
				TargetCell = CellIndex;
				break;
			}
		}
		if (TargetCell == INDEX_NONE)
		{
			for (int32 CellIndex = 0; CellIndex < GridCells.Num(); ++CellIndex)
			{
				if (GridCells[CellIndex].ItemID == QuickSlot.ItemID
					&& GridCells[CellIndex].Count < 64)
				{
					TargetCell = CellIndex;
					break;
				}
			}
		}
		if (TargetCell == INDEX_NONE)
		{
			if (StatusText)
			{
				StatusText->SetText(LOCTEXT("CraftGridFullSplit", "GRILLE PLEINE"));
			}
			return;
		}

		const int32 Split = UQuickSlotsInventorySystem::GetStackSplitCount(QuickSlot.ItemCount);
		if (!TakeFromInventorySlot(Index, QuickSlot.ItemID, Split))
		{
			if (StatusText)
			{
				StatusText->SetText(LOCTEXT("CraftTakeFailed", "OBJET INDISPONIBLE"));
			}
			return;
		}

		FGridCell& Target = GridCells[TargetCell];
		if (Target.IsEmpty())
		{
			Target.ItemID = QuickSlot.ItemID;
			Target.Count = 0;
		}
		Target.Count += Split;
		if (StatusText)
		{
			StatusText->SetText(FText::FromString(FString::Printf(TEXT("MOITIÉ PLACÉE : ×%d"), Split)));
		}
		RefreshAll();
		return;
	}

	if (!GridCells.IsValidIndex(Index) || GridCells[Index].IsEmpty())
	{
		return;
	}

	AActor* Pawn = GetOwningPlayerPawn();
	if (!Pawn)
	{
		return;
	}

	FGridCell& Source = GridCells[Index];
	const int32 Split = UQuickSlotsInventorySystem::GetStackSplitCount(Source.Count);
	int32 Remaining = 0;
	UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
		Pawn, Source.ItemID, Split, Remaining);
	const int32 Moved = Split - Remaining;
	if (Moved <= 0)
	{
		if (StatusText)
		{
			StatusText->SetText(LOCTEXT("CraftInventoryFull", "INVENTAIRE PLEIN"));
		}
		return;
	}

	Source.Count -= Moved;
	if (Source.Count <= 0)
	{
		Source = FGridCell();
	}
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(TEXT("MOITIÉ RENDUE : ×%d"), Moved)));
	}
	RefreshAll();
}

// ------------------------------- drag/drop --------------------------------

void UCraftingWidget::BeginDragFromSlot(const int32 Index, const bool bInventorySlot)
{
	FDragState NewState;
	if (bInventorySlot)
	{
		const FQuickSlotData QuickSlot = UQuickSlotsInventorySystem::GetQuickSlotData(Index);
		if (QuickSlot.IsEmpty())
		{
			return;
		}
		NewState.bActive = true;
		NewState.ItemID = QuickSlot.ItemID;
		NewState.Count = QuickSlot.ItemCount;
		NewState.SourceIndex = Index;
		NewState.bFromInventory = true;
	}
	else
	{
		if (!GridCells.IsValidIndex(Index) || GridCells[Index].IsEmpty())
		{
			return;
		}
		NewState.bActive = true;
		NewState.ItemID = GridCells[Index].ItemID;
		NewState.Count = GridCells[Index].Count;
		NewState.SourceIndex = Index;
		NewState.bFromInventory = false;
	}

	DragState = NewState;
	if (DragGhost)
	{
		if (DragGhostIcon)
		{
			DragGhostIcon->SetBrushFromTexture(
				FItemRegistry::Get().GetIcon(DragState.ItemID), false);
		}
		if (DragGhostCount)
		{
			DragGhostCount->SetText(CellCountText(DragState.Count));
		}
		DragGhost->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UCraftingWidget::UpdateDragGhost(const FVector2D& ScreenPosition)
{
	if (!DragGhost || !RootCanvas)
	{
		return;
	}

	const FGeometry& RootGeometry = RootCanvas->GetCachedGeometry();
	if (RootGeometry.GetAbsoluteSize().X <= 0.f)
	{
		return;
	}
	const FVector2D LocalPosition = RootGeometry.AbsoluteToLocal(ScreenPosition);
	if (UCanvasPanelSlot* GhostSlot = Cast<UCanvasPanelSlot>(DragGhost->Slot))
	{
		GhostSlot->SetPosition(LocalPosition - FVector2D(26.f, 26.f));
	}
}

void UCraftingWidget::UpdateDrag(const FVector2D& ScreenPosition)
{
	if (DragState.bActive)
	{
		UpdateDragGhost(ScreenPosition);
	}
}

UCraftSlotWidget* UCraftingWidget::FindSlotUnder(const FVector2D& ScreenPosition) const
{
	for (UCraftSlotWidget* CellWidget : GridSlots)
	{
		if (CellWidget && CellWidget->GetCachedGeometry().IsUnderLocation(ScreenPosition))
		{
			return CellWidget;
		}
	}
	for (UCraftSlotWidget* CellWidget : InventorySlots)
	{
		if (CellWidget && CellWidget->GetCachedGeometry().IsUnderLocation(ScreenPosition))
		{
			return CellWidget;
		}
	}
	return nullptr;
}

void UCraftingWidget::TransferGridToGrid(const int32 SourceIndex, const int32 TargetIndex)
{
	if (!GridCells.IsValidIndex(SourceIndex) || !GridCells.IsValidIndex(TargetIndex)
		|| SourceIndex == TargetIndex)
	{
		return;
	}

	FGridCell& Source = GridCells[SourceIndex];
	FGridCell& Target = GridCells[TargetIndex];
	if (Source.IsEmpty() || (!Target.IsEmpty() && Target.ItemID != Source.ItemID))
	{
		return;
	}

	int32 Move = Source.Count;
	if (!Target.IsEmpty())
	{
		Move = FMath::Min(Move, 64 - Target.Count);
	}
	if (Move <= 0)
	{
		return;
	}

	if (Target.IsEmpty())
	{
		Target.ItemID = Source.ItemID;
		Target.Count = 0;
	}
	Target.Count += Move;
	Source.Count -= Move;
	if (Source.Count <= 0)
	{
		Source = FGridCell();
	}
}

void UCraftingWidget::TransferInventoryToGrid(const int32 SourceSlot, const int32 TargetCell)
{
	if (!GridCells.IsValidIndex(TargetCell))
	{
		return;
	}

	const FQuickSlotData Source = UQuickSlotsInventorySystem::GetQuickSlotData(SourceSlot);
	if (Source.IsEmpty())
	{
		return;
	}

	FGridCell& Target = GridCells[TargetCell];
	if (!Target.IsEmpty() && Target.ItemID != Source.ItemID)
	{
		return;
	}

	int32 Move = Source.ItemCount;
	if (!Target.IsEmpty())
	{
		Move = FMath::Min(Move, 64 - Target.Count);
	}
	if (Move <= 0 || !TakeFromInventorySlot(SourceSlot, Source.ItemID, Move))
	{
		return;
	}

	if (Target.IsEmpty())
	{
		Target.ItemID = Source.ItemID;
		Target.Count = 0;
	}
	Target.Count += Move;
}

void UCraftingWidget::TransferGridToInventory(const int32 SourceCell, const int32 TargetSlot)
{
	if (!GridCells.IsValidIndex(SourceCell) || GridCells[SourceCell].IsEmpty())
	{
		return;
	}

	FGridCell& Source = GridCells[SourceCell];
	const FQuickSlotData Target = UQuickSlotsInventorySystem::GetQuickSlotData(TargetSlot);
	const bool bTargetFits = Target.IsEmpty()
		|| (Target.ItemID == Source.ItemID && Target.ItemCount < 64);
	if (!bTargetFits)
	{
		// Dropped on a different stack: try any slot, but keep the remainder in the grid.
		AActor* Pawn = GetOwningPlayerPawn();
		if (!Pawn)
		{
			return;
		}
		int32 Remaining = 0;
		UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
			Pawn, Source.ItemID, Source.Count, Remaining);
		const int32 Moved = Source.Count - Remaining;
		if (Moved > 0)
		{
			Source.Count -= Moved;
			if (Source.Count <= 0)
			{
				Source = FGridCell();
			}
		}
		return;
	}

	const int32 Capacity = Target.IsEmpty() ? 64 : 64 - Target.ItemCount;
	const int32 Move = FMath::Min(Source.Count, Capacity);
	if (Move <= 0)
	{
		return;
	}

	FQuickSlotData NewTarget = Target;
	if (NewTarget.IsEmpty())
	{
		NewTarget.ItemID = Source.ItemID;
		NewTarget.BlockID = static_cast<uint8>(
			FMath::Clamp(FItemRegistry::Get().GetBlockID(Source.ItemID), 0, 255));
		NewTarget.ItemCount = 0;
		NewTarget.MaxStackSize = 64;
	}
	NewTarget.ItemCount += Move;
	UQuickSlotsInventorySystem::SetQuickSlotData(TargetSlot, NewTarget);
	UQuickSlotsInventorySystem::RefreshPlayerQuickSlotHud(GetOwningPlayerPawn());

	Source.Count -= Move;
	if (Source.Count <= 0)
	{
		Source = FGridCell();
	}
}

void UCraftingWidget::TransferInventoryToInventory(const int32 SourceSlot, const int32 TargetSlot)
{
	if (SourceSlot == TargetSlot)
	{
		return;
	}

	FQuickSlotData Source = UQuickSlotsInventorySystem::GetQuickSlotData(SourceSlot);
	FQuickSlotData Target = UQuickSlotsInventorySystem::GetQuickSlotData(TargetSlot);
	if (Source.IsEmpty())
	{
		return;
	}

	if (Target.IsEmpty())
	{
		UQuickSlotsInventorySystem::SetQuickSlotData(TargetSlot, Source);
		FQuickSlotData Empty;
		Empty.MaxStackSize = 64;
		UQuickSlotsInventorySystem::SetQuickSlotData(SourceSlot, Empty);
	}
	else if (Target.ItemID == Source.ItemID)
	{
		const int32 Move = FMath::Min(Source.ItemCount, 64 - Target.ItemCount);
		if (Move <= 0)
		{
			return;
		}
		Target.ItemCount += Move;
		Source.ItemCount -= Move;
		if (Source.ItemCount <= 0)
		{
			Source = FQuickSlotData();
			Source.MaxStackSize = 64;
		}
		UQuickSlotsInventorySystem::SetQuickSlotData(TargetSlot, Target);
		UQuickSlotsInventorySystem::SetQuickSlotData(SourceSlot, Source);
	}
	else
	{
		UQuickSlotsInventorySystem::SetQuickSlotData(TargetSlot, Source);
		UQuickSlotsInventorySystem::SetQuickSlotData(SourceSlot, Target);
	}

	UQuickSlotsInventorySystem::RefreshPlayerQuickSlotHud(GetOwningPlayerPawn());
}

void UCraftingWidget::EndDrag(const FVector2D& ScreenPosition)
{
	if (!DragState.bActive)
	{
		return;
	}

	const FDragState Drag = DragState;
	DragState = FDragState();
	if (DragGhost)
	{
		DragGhost->SetVisibility(ESlateVisibility::Collapsed);
	}

	UCraftSlotWidget* Target = FindSlotUnder(ScreenPosition);
	if (!Target
		|| (Target->IsInventorySlot() == Drag.bFromInventory
			&& Target->GetSlotIndex() == Drag.SourceIndex))
	{
		RefreshAll();
		return;
	}

	if (!Drag.bFromInventory && Target->IsInventorySlot())
	{
		TransferGridToInventory(Drag.SourceIndex, Target->GetSlotIndex());
	}
	else if (Drag.bFromInventory && !Target->IsInventorySlot())
	{
		TransferInventoryToGrid(Drag.SourceIndex, Target->GetSlotIndex());
	}
	else if (!Drag.bFromInventory && !Target->IsInventorySlot())
	{
		TransferGridToGrid(Drag.SourceIndex, Target->GetSlotIndex());
	}
	else
	{
		TransferInventoryToInventory(Drag.SourceIndex, Target->GetSlotIndex());
	}

	RefreshAll();
}

// ------------------------------- crafting ---------------------------------

bool UCraftingWidget::CraftCurrentRecipe()
{
	FCraftingMatch Match;
	if (!BuildMatch(Match))
	{
		if (StatusText)
		{
			StatusText->SetText(LOCTEXT("CraftNoRecipe", "AUCUNE RECETTE"));
		}
		return false;
	}

	for (const int32 CellIndex : Match.MatchedCells)
	{
		if (!GridCells.IsValidIndex(CellIndex) || GridCells[CellIndex].IsEmpty())
		{
			continue;
		}
		GridCells[CellIndex].Count -= 1;
		if (GridCells[CellIndex].Count <= 0)
		{
			GridCells[CellIndex] = FGridCell();
		}
	}

	GrantOutput(Match.OutputItemID, Match.OutputCount);
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(
			TEXT("FABRIQUÉ : %s  ×%d"),
			*FItemRegistry::Get().GetDisplayName(Match.OutputItemID).ToString(),
			Match.OutputCount)));
	}
	RefreshAll();
	return true;
}

void UCraftingWidget::HandleCraft()
{
	CraftCurrentRecipe();
}

void UCraftingWidget::HandleClear()
{
	for (int32 Index = 0; Index < GridCells.Num(); ++Index)
	{
		ReturnGridCell(Index);
	}
	if (StatusText)
	{
		StatusText->SetText(LOCTEXT("CraftCleared", "GRILLE VIDÉE"));
	}
	RefreshAll();
}

void UCraftingWidget::HandleClose()
{
	HideCraftingTable();
}

void UCraftingWidget::ShowCraftingTable(AWorldGenerator* Generator)
{
	CraftingGenerator = Generator;
	if (GridCells.Num() != CraftGridCells)
	{
		GridCells.Init(FGridCell(), CraftGridCells);
	}
	RefreshAccumulator = 0.0f;
	SetVisibility(ESlateVisibility::Visible);
	RefreshAll();

	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(CraftButton ? CraftButton->TakeWidget() : TakeWidget());
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void UCraftingWidget::HideCraftingTable()
{
	if (DragState.bActive)
	{
		DragState = FDragState();
		if (DragGhost)
		{
			DragGhost->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	ReturnAllGridItems();
	RefreshAll();
	SetVisibility(ESlateVisibility::Collapsed);
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = false;
	}
}

void UCraftingWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!IsVisible() || DragState.bActive)
	{
		return;
	}

	RefreshAccumulator += InDeltaTime;
	if (RefreshAccumulator >= 0.5f)
	{
		RefreshAccumulator = 0.0f;
		// Only rebuild when the inventory actually changed; rebuilding every 0.5 s would
		// destroy the widget under the cursor.
		if (ComputeInventorySignature() != LastInventorySignature)
		{
			RefreshAll();
		}
	}
}

#undef LOCTEXT_NAMESPACE
