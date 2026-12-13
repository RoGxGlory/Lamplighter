#include "UI/InventoryWidget.h"

#include "Blueprint/WidgetTree.h"
#include "BlockItemPickup.h"
#include "ChunkActor.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Crafting/CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Items/ItemRegistry.h"
#include "MobCharacter.h"
#include "PlayerVitalSystem.h"
#include "QuickSlotsInventorySystem.h"
#include "UI/LamplighterUIStyle.h"
#include "UI/UiKit.h"
#include "UI/RecipeBookWidget.h"
#include "Input/LamplighterInputBindings.h"
#include "UI/ThreatRules.h"
#include "WorldGenerator.h"

#define LOCTEXT_NAMESPACE "LamplighterUI"

namespace
{
	constexpr float InventoryRefreshSeconds = 0.25f;
	constexpr float InventoryDragThreshold = 6.0f;

	FLinearColor InventorySlotHoverColor()
	{
		return LamplighterUI::Raised() * 0.65f + LamplighterUI::Sodium() * 0.35f;
	}

	FLinearColor InventorySlotPressedColor()
	{
		return LamplighterUI::Raised() * 0.45f + LamplighterUI::Sodium() * 0.55f;
	}
}

// =========================== UInventorySlotWidget =========================

void UInventorySlotWidget::Setup(
	UInventoryWidget* InOwner, const int32 InSlotIndex, const bool bInHandCell)
{
	Owner = InOwner;
	SlotIndex = InSlotIndex;
	bHandCell = bInHandCell;
	SetVisibility(ESlateVisibility::Visible);
}

TSharedRef<SWidget> UInventorySlotWidget::RebuildWidget()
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
		Frame->SetPadding(FMargin(4.f));

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>();
		Overlay->SetVisibility(ESlateVisibility::HitTestInvisible);
		Frame->SetContent(Overlay);

		Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("SlotIcon"));
		Icon->SetVisibility(ESlateVisibility::Hidden);
		if (UOverlaySlot* IconSlot = Overlay->AddChildToOverlay(Icon))
		{
			IconSlot->SetHorizontalAlignment(HAlign_Fill);
			IconSlot->SetVerticalAlignment(VAlign_Fill);
			IconSlot->SetPadding(FMargin(3.f));
		}

		KeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SlotKey"));
		KeyText->SetText(FText::AsNumber(SlotIndex + 1));
		KeyText->SetFont(MonoFont(8));
		KeyText->SetColorAndOpacity(FSlateColor(Ash()));
		if (bHandCell)
		{
			KeyText->SetVisibility(ESlateVisibility::Hidden);
		}
		if (UOverlaySlot* KeySlot = Overlay->AddChildToOverlay(KeyText))
		{
			KeySlot->SetHorizontalAlignment(HAlign_Left);
			KeySlot->SetVerticalAlignment(VAlign_Top);
		}

		CountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SlotCount"));
		CountText->SetFont(MonoFont(9));
		CountText->SetColorAndOpacity(FSlateColor(Bone()));
		if (UOverlaySlot* CountSlot = Overlay->AddChildToOverlay(CountText))
		{
			CountSlot->SetHorizontalAlignment(HAlign_Right);
			CountSlot->SetVerticalAlignment(VAlign_Bottom);
		}

		WidgetTree->RootWidget = Frame;
	}

	return Super::RebuildWidget();
}

void UInventorySlotWidget::SetStack(const FQuickSlotData& SlotData, const bool bInSelected)
{
	bSelected = bInSelected;
	ApplyBackground(false);

	if (!Icon || !CountText)
	{
		return;
	}

	if (SlotData.IsEmpty())
	{
		Icon->SetVisibility(ESlateVisibility::Hidden);
		CountText->SetText(FText::GetEmpty());
		return;
	}

	UTexture2D* Texture = FItemRegistry::Get().GetIcon(SlotData.ItemID);
	if (!Texture && SlotData.BlockID != 0)
	{
		Texture = AChunkActor::GetBlockIconTexture(SlotData.BlockID);
	}
	if (Texture)
	{
		Icon->SetBrushFromTexture(Texture, false);
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		Icon->SetVisibility(ESlateVisibility::Hidden);
	}
	CountText->SetText(FText::AsNumber(SlotData.ItemCount));
}

void UInventorySlotWidget::ApplyBackground(const bool bHovered)
{
	if (Frame)
	{
		Frame->SetBrushColor(
			bHovered
				? InventorySlotHoverColor()
				: (bSelected ? LamplighterUI::Sodium() : LamplighterUI::Raised()));
	}
}

FReply UInventorySlotWidget::NativeOnMouseButtonDown(
	const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (Owner.IsValid())
		{
			if (bHandCell)
			{
				Owner->HandleHandCellRightClicked(SlotIndex, MouseEvent.GetScreenSpacePosition());
			}
			else
			{
				Owner->HandleSlotRightClicked(SlotIndex, MouseEvent.GetScreenSpacePosition());
			}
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
		Frame->SetBrushColor(InventorySlotPressedColor());
	}
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UInventorySlotWidget::NativeOnMouseMove(
	const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bPressed)
	{
		return FReply::Unhandled();
	}

	if (!bDragging
		&& !bHandCell
		&& FVector2D::Distance(PressScreenPosition, MouseEvent.GetScreenSpacePosition())
			> InventoryDragThreshold)
	{
		bDragging = true;
		if (Owner.IsValid())
		{
			Owner->BeginSlotDrag(SlotIndex);
		}
	}

	if (bDragging && Owner.IsValid())
	{
		Owner->UpdateSlotDrag(MouseEvent.GetScreenSpacePosition());
	}
	return FReply::Handled();
}

FReply UInventorySlotWidget::NativeOnMouseButtonUp(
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
			Owner->EndSlotDrag(MouseEvent.GetScreenSpacePosition());
		}
	}
	else if (Owner.IsValid())
	{
		if (bHandCell)
		{
			Owner->HandleHandCellClicked(SlotIndex);
		}
		else
		{
			Owner->HandleSlotClicked(SlotIndex);
		}
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void UInventorySlotWidget::NativeOnMouseEnter(
	const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bPressed)
	{
		ApplyBackground(true);
	}
}

void UInventorySlotWidget::NativeOnMouseLeave(const FPointerEvent& MouseEvent)
{
	if (!bPressed)
	{
		ApplyBackground(false);
	}
}

// ============================== UInventoryWidget ===========================

UInventoryWidget::UInventoryWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

TSharedRef<SWidget> UInventoryWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UInventoryWidget::BuildLayout()
{
	using namespace LamplighterUI;

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	// Dimmed, not blacked out: the room must stay readable while the inventory is open.
	UBorder* Scrim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Scrim"));
	Scrim->SetBrushColor(FLinearColor(0.043f, 0.055f, 0.067f, 0.55f));
	Scrim->SetPadding(FMargin(0.f));
	if (UCanvasPanelSlot* ScrimSlot = RootCanvas->AddChildToCanvas(Scrim))
	{
		ScrimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ScrimSlot->SetOffsets(FMargin(0.f));
		ScrimSlot->SetAlignment(FVector2D(0.f, 0.f));
	}

	// Warm 6 px rim lives behind the panel and is transparent until an Angel is close.
	ThreatBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ThreatBorder"));
	ThreatBorder->SetBrushColor(FLinearColor(0.91f, 0.64f, 0.24f, 0.f));
	ThreatBorder->SetPadding(FMargin(6.f));
	if (UCanvasPanelSlot* ThreatSlot = RootCanvas->AddChildToCanvas(ThreatBorder))
	{
		ThreatSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		ThreatSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		ThreatSlot->SetAutoSize(true);
	}

	UBorder* PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
	ApplyPanelSkin(PanelBorder, PanelSkin::Slim, FMargin(PanelSkin::SlimMargin));
	PanelBorder->SetPadding(FMargin(36.f, 30.f));
	ThreatBorder->SetContent(PanelBorder);
	Panel = PanelBorder;

	UVerticalBox* PanelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PanelBox"));
	PanelBorder->SetContent(PanelBox);

	UTextBlock* Kicker = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Kicker"));
	Kicker->SetText(LOCTEXT("InventoryKicker", "FIELD KIT"));
	Kicker->SetFont(MonoFont(10));
	Kicker->SetColorAndOpacity(FSlateColor(Ash()));
	if (UVerticalBoxSlot* KickerSlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Kicker)))
	{
		KickerSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Title"));
	Title->SetText(LOCTEXT("InventoryTitle", "INVENTAIRE"));
	Title->SetFont(DisplayFont(26, 36));
	Title->SetColorAndOpacity(FSlateColor(Bone()));

	UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("TitleRow"));
	PanelBox->AddChildToVerticalBox(TitleRow);
	if (UHorizontalBoxSlot* TitleSlot = Cast<UHorizontalBoxSlot>(
		TitleRow->AddChildToHorizontalBox(Title)))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}
	UButton* HeaderClose = MakeCloseButton(WidgetTree, TEXT("InventoryClose"));
	HeaderClose->OnClicked.AddDynamic(this, &UInventoryWidget::HandleCloseClicked);
	if (UHorizontalBoxSlot* CloseSlot = Cast<UHorizontalBoxSlot>(
		TitleRow->AddChildToHorizontalBox(HeaderClose)))
	{
		CloseSlot->SetHorizontalAlignment(HAlign_Right);
		CloseSlot->SetVerticalAlignment(VAlign_Center);
	}

	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Body"));
	if (UVerticalBoxSlot* BodySlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Body)))
	{
		BodySlot->SetPadding(FMargin(0.f, 22.f, 0.f, 0.f));
	}

	// 3x3 interactive quick slots.
	UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass(), TEXT("Grid"));
	Grid->SetSlotPadding(FMargin(3.f));
	if (UHorizontalBoxSlot* GridSlot = Cast<UHorizontalBoxSlot>(Body->AddChildToHorizontalBox(Grid)))
	{
		GridSlot->SetVerticalAlignment(VAlign_Top);
	}

	for (int32 Index = 0; Index < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++Index)
	{
		UInventorySlotWidget* SlotWidget = WidgetTree->ConstructWidget<UInventorySlotWidget>();
		SlotWidget->Setup(this, Index);
		SlotWidgets.Add(SlotWidget);

		USizeBox* SlotSize = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			FName(*FString::Printf(TEXT("SlotSize%d"), Index)));
		SlotSize->SetWidthOverride(62.f);
		SlotSize->SetHeightOverride(62.f);
		SlotSize->SetContent(SlotWidget);

		if (UUniformGridSlot* GridSlot = Grid->AddChildToUniformGrid(SlotSize, Index / 3, Index % 3))
		{
			GridSlot->SetHorizontalAlignment(HAlign_Center);
			GridSlot->SetVerticalAlignment(VAlign_Center);
		}
	}

	// Vitals / progression summary.
	UVerticalBox* VitalsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VitalsBox"));
	if (UHorizontalBoxSlot* VitalsSlot = Cast<UHorizontalBoxSlot>(Body->AddChildToHorizontalBox(VitalsBox)))
	{
		VitalsSlot->SetPadding(FMargin(26.f, 2.f, 0.f, 0.f));
		VitalsSlot->SetVerticalAlignment(VAlign_Top);
	}

	UTextBlock* VitalsKicker = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("VitalsKicker"));
	VitalsKicker->SetText(LOCTEXT("InventoryVitals", "STATE"));
	VitalsKicker->SetFont(MonoFont(9));
	VitalsKicker->SetColorAndOpacity(FSlateColor(Ash()));
	VitalsBox->AddChildToVerticalBox(VitalsKicker);

	const auto AddVitalsLine = [this, VitalsBox](TObjectPtr<UTextBlock>& OutText, const TCHAR* Name)
	{
		OutText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
		OutText->SetFont(MonoFont(11));
		OutText->SetColorAndOpacity(FSlateColor(Bone()));
		if (UVerticalBoxSlot* LineSlot = Cast<UVerticalBoxSlot>(VitalsBox->AddChildToVerticalBox(OutText)))
		{
			LineSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
		}
	};
	AddVitalsLine(HealthText, TEXT("HealthText"));
	AddVitalsLine(StaminaText, TEXT("StaminaText"));
	AddVitalsLine(ArmorText, TEXT("ArmorText"));
	AddVitalsLine(LevelText, TEXT("LevelText"));

	BuildHandCrafting(PanelBox);

	// Selected slot name.
	UTextBlock* SelectedKicker = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SelectedKicker"));
	SelectedKicker->SetText(LOCTEXT("InventorySelected", "SELECTED"));
	SelectedKicker->SetFont(MonoFont(9));
	SelectedKicker->SetColorAndOpacity(FSlateColor(Ash()));
	if (UVerticalBoxSlot* SelectedKickerSlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(SelectedKicker)))
	{
		SelectedKickerSlot->SetPadding(FMargin(0.f, 22.f, 0.f, 0.f));
	}

	SelectedName = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SelectedName"));
	SelectedName->SetText(LOCTEXT("InventoryEmpty", "EMPTY"));
	SelectedName->SetFont(DisplayFont(16, 22));
	SelectedName->SetColorAndOpacity(FSlateColor(TextRest()));
	PanelBox->AddChildToVerticalBox(SelectedName);

	UTextBlock* Hint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Hint"));
	Hint->SetText(LOCTEXT("InventoryHint", "Glisser : échanger  ·  clic droit : moitié  ·  Tab : fermer"));
	Hint->SetFont(MonoFont(9));
	Hint->SetColorAndOpacity(FSlateColor(Ash()));
	if (UVerticalBoxSlot* HintSlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Hint)))
	{
		HintSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	BuildDragGhost();
	RefreshFromInventory();
}

void UInventoryWidget::BuildHandCrafting(UVerticalBox* Parent)
{
	using namespace LamplighterUI;

	HandCells.Init(FHandCell(), 4);

	UTextBlock* Kicker = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("CraftKicker"));
	Kicker->SetText(LOCTEXT("InventoryCraft", "ÉTABLI PORTATIF · 2×2"));
	Kicker->SetFont(MonoFont(9));
	Kicker->SetColorAndOpacity(FSlateColor(Ash()));
	if (UVerticalBoxSlot* KickerSlot = Cast<UVerticalBoxSlot>(Parent->AddChildToVerticalBox(Kicker)))
	{
		KickerSlot->SetPadding(FMargin(0.f, 20.f, 0.f, 0.f));
	}

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("CraftRow"));
	if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(Parent->AddChildToVerticalBox(Row)))
	{
		RowSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	UVerticalBox* GridColumn = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("CraftGrid"));
	if (UHorizontalBoxSlot* GridSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(GridColumn)))
	{
		GridSlot->SetVerticalAlignment(VAlign_Center);
	}

	for (int32 RowIndex = 0; RowIndex < 2; ++RowIndex)
	{
		UHorizontalBox* GridRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		for (int32 ColumnIndex = 0; ColumnIndex < 2; ++ColumnIndex)
		{
			const int32 CellIndex = RowIndex * 2 + ColumnIndex;
			UInventorySlotWidget* Cell = WidgetTree->ConstructWidget<UInventorySlotWidget>();
			Cell->Setup(this, CellIndex, true);
			HandCellWidgets.Add(Cell);

			USizeBox* CellSize = WidgetTree->ConstructWidget<USizeBox>();
			CellSize->SetWidthOverride(52.f);
			CellSize->SetHeightOverride(52.f);
			CellSize->SetContent(Cell);
			if (UHorizontalBoxSlot* CellSlot = Cast<UHorizontalBoxSlot>(GridRow->AddChildToHorizontalBox(CellSize)))
			{
				CellSlot->SetPadding(FMargin(2.f));
			}
		}
		GridColumn->AddChildToVerticalBox(GridRow);
	}

	UTextBlock* Arrow = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("CraftArrow"));
	Arrow->SetText(FText::FromString(TEXT("→")));
	Arrow->SetFont(MonoFont(16));
	Arrow->SetColorAndOpacity(FSlateColor(Ash()));
	if (UHorizontalBoxSlot* ArrowSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(Arrow)))
	{
		ArrowSlot->SetVerticalAlignment(VAlign_Center);
		ArrowSlot->SetPadding(FMargin(14.f, 0.f, 14.f, 0.f));
	}

	UVerticalBox* OutputColumn = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("CraftOutputColumn"));
	if (UHorizontalBoxSlot* OutputSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(OutputColumn)))
	{
		OutputSlot->SetVerticalAlignment(VAlign_Center);
	}

	USizeBox* OutputSize = WidgetTree->ConstructWidget<USizeBox>();
	OutputSize->SetWidthOverride(52.f);
	OutputSize->SetHeightOverride(52.f);
	CraftOutputIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("CraftOutputIcon"));
	CraftOutputIcon->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.25f));
	UBorder* OutputFrame = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("CraftOutputFrame"));
	OutputFrame->SetBrushColor(Raised());
	OutputFrame->SetPadding(FMargin(1.f));
	UBorder* OutputFill = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("CraftOutputFill"));
	OutputFill->SetBrushColor(Surface() * 1.3f);
	OutputFill->SetPadding(FMargin(5.f));
	OutputFill->SetContent(CraftOutputIcon);
	OutputFrame->SetContent(OutputFill);
	OutputSize->SetContent(OutputFrame);
	OutputColumn->AddChildToVerticalBox(OutputSize);

	CraftOutputText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("CraftOutputText"));
	CraftOutputText->SetText(FText::FromString(TEXT("—")));
	CraftOutputText->SetFont(MonoFont(10));
	CraftOutputText->SetColorAndOpacity(FSlateColor(TextRest()));
	OutputColumn->AddChildToVerticalBox(CraftOutputText);

	CraftButton = MakeCompactButton(
		WidgetTree,
		TEXT("CraftButton"),
		LOCTEXT("InventoryCraftButton", "FABRIQUER"),
		MonoFont(10),
		TEXT("ui_craft"));
	CraftButton->SetIsEnabled(false);
	CraftButton->OnClicked.AddDynamic(this, &UInventoryWidget::HandleCraftButton);
	if (UVerticalBoxSlot* ButtonSlot = Cast<UVerticalBoxSlot>(OutputColumn->AddChildToVerticalBox(CraftButton)))
	{
		ButtonSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	HandRecipeBook = WidgetTree->ConstructWidget<URecipeBookWidget>();
	HandRecipeBook->InitializeBook(ECraftStation::Hand);
	HandRecipeBook->SetBookSize(FVector2D(560.f, 170.f));
	HandRecipeBook->OnRecipeChosen.AddDynamic(this, &UInventoryWidget::SelectHandRecipe);
	if (UVerticalBoxSlot* BookSlot = Cast<UVerticalBoxSlot>(
		Parent->AddChildToVerticalBox(HandRecipeBook)))
	{
		BookSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	}
}

void UInventoryWidget::BuildDragGhost()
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
	IconSize->SetWidthOverride(40.f);
	IconSize->SetHeightOverride(40.f);
	DragGhostIcon = WidgetTree->ConstructWidget<UImage>();
	IconSize->SetContent(DragGhostIcon);
	if (UOverlaySlot* IconSlot = GhostOverlay->AddChildToOverlay(IconSize))
	{
		IconSlot->SetHorizontalAlignment(HAlign_Center);
		IconSlot->SetVerticalAlignment(VAlign_Center);
	}

	DragGhostCount = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DragGhostCount"));
	DragGhostCount->SetFont(MonoFont(10));
	DragGhostCount->SetColorAndOpacity(FSlateColor(Sodium()));
	DragGhostCount->SetShadowOffset(FVector2D(1.f, 1.f));
	DragGhostCount->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
	if (UOverlaySlot* CountSlot = GhostOverlay->AddChildToOverlay(DragGhostCount))
	{
		CountSlot->SetHorizontalAlignment(HAlign_Right);
		CountSlot->SetVerticalAlignment(VAlign_Bottom);
	}

	if (UCanvasPanelSlot* GhostSlot = RootCanvas->AddChildToCanvas(DragGhost))
	{
		GhostSlot->SetSize(FVector2D(62.f, 62.f));
		GhostSlot->SetAutoSize(false);
		GhostSlot->SetZOrder(100);
	}
}

AWorldGenerator* UInventoryWidget::ResolveWorldGenerator()
{
	if (AWorldGenerator* Cached = CachedWorldGenerator.Get())
	{
		return Cached;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AWorldGenerator> It(World); It; ++It)
		{
			CachedWorldGenerator = *It;
			return *It;
		}
	}
	return nullptr;
}

UInventorySlotWidget* UInventoryWidget::FindSlotUnder(const FVector2D& ScreenPosition) const
{
	for (UInventorySlotWidget* SlotWidget : SlotWidgets)
	{
		if (SlotWidget && SlotWidget->GetCachedGeometry().IsUnderLocation(ScreenPosition))
		{
			return SlotWidget;
		}
	}
	return nullptr;
}

void UInventoryWidget::HandleSlotClicked(const int32 SlotIndex)
{
	if (HeldItemCount > 0)
	{
		PlaceHeldItems(SlotIndex, HeldItemCount);
		RefreshFromInventory();
		return;
	}

	// With an empty hand, clicking a slot selects it through the HUD's own selection event.
	UUserWidget* Hud = UQuickSlotsInventorySystem::ResolveQuickSlotsWidget(GetOwningPlayerPawn());
	if (Hud)
	{
		UQuickSlotsInventorySystem::SetSelectedQuickSlotIndex(Hud, SlotIndex);
	}
	UQuickSlotsInventorySystem::RefreshPlayerQuickSlotHud(GetOwningPlayerPawn());
	RefreshFromInventory();
}

void UInventoryWidget::HandleSlotRightClicked(
	const int32 SlotIndex, const FVector2D& ScreenPosition)
{
	AActor* Pawn = GetOwningPlayerPawn();
	if (!Pawn)
	{
		return;
	}

	// Holding a half stack: right-click places one item.
	if (HeldItemCount > 0)
	{
		if (PlaceHeldItems(SlotIndex, 1) > 0)
		{
			RefreshFromInventory();
		}
		return;
	}

	// Empty hand: pick up half of the clicked stack.
	const FQuickSlotData Source = UQuickSlotsInventorySystem::GetQuickSlotData(SlotIndex);
	if (Source.IsEmpty())
	{
		return;
	}

	const int32 Split = UQuickSlotsInventorySystem::GetStackSplitCount(Source.ItemCount);
	const int32 Removed = UQuickSlotsInventorySystem::RemoveItemFromPlayerInventorySlot(
		Pawn, SlotIndex, Source.ItemID, Split);
	if (Removed <= 0)
	{
		return;
	}

	HeldItemID = Source.ItemID;
	HeldItemCount = Removed;
	EnsureGhostFromHeld();
	UpdateHeldGhost(ScreenPosition);
	RefreshFromInventory();
}

void UInventoryWidget::EnsureGhostFromHeld()
{
	if (!DragGhost || HeldItemCount <= 0)
	{
		return;
	}
	if (DragGhostIcon)
	{
		DragGhostIcon->SetBrushFromTexture(FItemRegistry::Get().GetIcon(HeldItemID), false);
	}
	if (DragGhostCount)
	{
		DragGhostCount->SetText(FText::FromString(
			FString::Printf(TEXT("×%d"), HeldItemCount)));
	}
	DragGhost->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UInventoryWidget::UpdateHeldGhost(const FVector2D& ScreenPosition)
{
	if (HeldItemCount <= 0 || !DragGhost || !RootCanvas)
	{
		return;
	}
	const FGeometry& RootGeometry = RootCanvas->GetCachedGeometry();
	if (RootGeometry.GetAbsoluteSize().X <= 0.f)
	{
		return;
	}
	const FVector2D Local = RootGeometry.AbsoluteToLocal(ScreenPosition);
	if (UCanvasPanelSlot* GhostSlot = Cast<UCanvasPanelSlot>(DragGhost->Slot))
	{
		GhostSlot->SetPosition(Local - FVector2D(31.f, 31.f));
	}
}

int32 UInventoryWidget::PlaceHeldItems(const int32 SlotIndex, const int32 MaxCount)
{
	if (HeldItemCount <= 0 || MaxCount <= 0)
	{
		return 0;
	}

	const FQuickSlotData Target = UQuickSlotsInventorySystem::GetQuickSlotData(SlotIndex);
	if (!Target.IsEmpty() && Target.ItemID != HeldItemID)
	{
		return 0;
	}

	const int32 Capacity = Target.IsEmpty() ? 64 : 64 - Target.ItemCount;
	const int32 Move = FMath::Min3(HeldItemCount, MaxCount, Capacity);
	if (Move <= 0)
	{
		return 0;
	}

	FQuickSlotData NewTarget = Target;
	if (NewTarget.IsEmpty())
	{
		NewTarget.ItemID = HeldItemID;
		NewTarget.BlockID = static_cast<uint8>(
			FMath::Clamp(FItemRegistry::Get().GetBlockID(HeldItemID), 0, 255));
		NewTarget.ItemCount = 0;
		NewTarget.MaxStackSize = 64;
	}
	NewTarget.ItemCount += Move;
	UQuickSlotsInventorySystem::SetQuickSlotData(SlotIndex, NewTarget);

	HeldItemCount -= Move;
	if (HeldItemCount <= 0)
	{
		HeldItemID = 0;
		HeldItemCount = 0;
		if (DragGhost)
		{
			DragGhost->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	else
	{
		EnsureGhostFromHeld();
	}

	UQuickSlotsInventorySystem::RefreshPlayerQuickSlotHud(GetOwningPlayerPawn());
	return Move;
}

bool UInventoryWidget::BuildHandMatch(FCraftingMatch& OutMatch) const
{
	TArray<int32> Grid;
	Grid.Init(0, 9);
	if (HandCells.Num() == 4)
	{
		Grid[0] = HandCells[0].ItemID;
		Grid[1] = HandCells[1].ItemID;
		Grid[3] = HandCells[2].ItemID;
		Grid[4] = HandCells[3].ItemID;
	}
	return FCraftingRecipeRegistry::Get().TryMatch(Grid, ECraftStation::Hand, OutMatch);
}

void UInventoryWidget::RefreshHandCrafting()
{
	for (int32 CellIndex = 0; CellIndex < HandCellWidgets.Num(); ++CellIndex)
	{
		FQuickSlotData Data;
		if (HandCells.IsValidIndex(CellIndex))
		{
			Data.ItemID = HandCells[CellIndex].ItemID;
			Data.ItemCount = HandCells[CellIndex].Count;
			Data.MaxStackSize = 64;
		}
		HandCellWidgets[CellIndex]->SetStack(Data, false);
	}

	FCraftingMatch Match;
	const bool bMatched = BuildHandMatch(Match);
	if (CraftOutputIcon)
	{
		if (bMatched)
		{
			if (UTexture2D* Texture = FItemRegistry::Get().GetIcon(Match.OutputItemID))
			{
				CraftOutputIcon->SetBrushFromTexture(Texture, false);
				CraftOutputIcon->SetColorAndOpacity(FLinearColor::White);
			}
		}
		else
		{
			CraftOutputIcon->SetBrush(FSlateBrush());
			CraftOutputIcon->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.25f));
		}
	}
	if (CraftOutputText)
	{
		CraftOutputText->SetText(bMatched
			? FText::FromString(FString::Printf(
				TEXT("%s  ×%d"),
				*FItemRegistry::Get().GetDisplayName(Match.OutputItemID).ToString(),
				Match.OutputCount))
			: FText::FromString(TEXT("—")));
		CraftOutputText->SetColorAndOpacity(
			FSlateColor(bMatched ? LamplighterUI::Bone() : LamplighterUI::Ash()));
	}
	if (CraftButton)
	{
		CraftButton->SetIsEnabled(bMatched);
	}
}

void UInventoryWidget::UpdateHeldGhostToMouse()
{
	if (HeldItemCount <= 0)
	{
		return;
	}
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (APlayerController* PC = GetOwningPlayer())
	{
		if (PC->GetMousePosition(MouseX, MouseY))
		{
			UpdateHeldGhost(FVector2D(MouseX, MouseY));
		}
	}
}

void UInventoryWidget::HandleHandCellClicked(const int32 CellIndex)
{
	if (!HandCells.IsValidIndex(CellIndex))
	{
		return;
	}

	if (HeldItemCount > 0)
	{
		PlaceHeldItemsInHandCell(CellIndex, HeldItemCount);
		return;
	}

	FHandCell& Cell = HandCells[CellIndex];
	if (Cell.IsEmpty())
	{
		return;
	}

	HeldItemID = Cell.ItemID;
	HeldItemCount = Cell.Count;
	Cell = FHandCell();
	EnsureGhostFromHeld();
	UpdateHeldGhostToMouse();
	RefreshHandCrafting();
}

void UInventoryWidget::HandleHandCellRightClicked(
	const int32 CellIndex, const FVector2D& ScreenPosition)
{
	if (!HandCells.IsValidIndex(CellIndex))
	{
		return;
	}

	if (HeldItemCount > 0)
	{
		PlaceHeldItemsInHandCell(CellIndex, 1);
		return;
	}

	FHandCell& Cell = HandCells[CellIndex];
	if (Cell.IsEmpty())
	{
		return;
	}

	const int32 Split = UQuickSlotsInventorySystem::GetStackSplitCount(Cell.Count);
	HeldItemID = Cell.ItemID;
	HeldItemCount = Split;
	Cell.Count -= Split;
	if (Cell.Count <= 0)
	{
		Cell = FHandCell();
	}
	EnsureGhostFromHeld();
	UpdateHeldGhost(ScreenPosition);
	RefreshHandCrafting();
}

int32 UInventoryWidget::PlaceHeldItemsInHandCell(
	const int32 CellIndex, const int32 MaxCount)
{
	if (!HandCells.IsValidIndex(CellIndex) || HeldItemCount <= 0 || MaxCount <= 0)
	{
		return 0;
	}

	FHandCell& Cell = HandCells[CellIndex];
	if (!Cell.IsEmpty() && Cell.ItemID != HeldItemID)
	{
		return 0;
	}

	const int32 Capacity = Cell.IsEmpty() ? 64 : 64 - Cell.Count;
	const int32 Move = FMath::Min3(HeldItemCount, MaxCount, Capacity);
	if (Move <= 0)
	{
		return 0;
	}

	if (Cell.IsEmpty())
	{
		Cell.ItemID = HeldItemID;
		Cell.Count = 0;
	}
	Cell.Count += Move;
	HeldItemCount -= Move;
	if (HeldItemCount <= 0)
	{
		HeldItemID = 0;
		HeldItemCount = 0;
		if (DragGhost)
		{
			DragGhost->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	else
	{
		EnsureGhostFromHeld();
	}
	RefreshHandCrafting();
	return Move;
}

void UInventoryWidget::GiveCraftOutput(const int32 ItemID, const int32 Count)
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
		SpawnHeldOverflow(ItemID, Remaining);
	}
}

void UInventoryWidget::HandleCraftButton()
{
	FCraftingMatch Match;
	if (!BuildHandMatch(Match))
	{
		return;
	}

	static const int32 MapNineToHand[9] = { 0, 1, -1, 2, 3, -1, -1, -1, -1 };
	for (const int32 NineIndex : Match.MatchedCells)
	{
		if (NineIndex < 0 || NineIndex >= 9)
		{
			continue;
		}
		const int32 CellIndex = MapNineToHand[NineIndex];
		if (CellIndex < 0 || !HandCells.IsValidIndex(CellIndex)
			|| HandCells[CellIndex].IsEmpty())
		{
			continue;
		}
		HandCells[CellIndex].Count -= 1;
		if (HandCells[CellIndex].Count <= 0)
		{
			HandCells[CellIndex] = FHandCell();
		}
	}

	GiveCraftOutput(Match.OutputItemID, Match.OutputCount);
	RefreshHandCrafting();
	RefreshFromInventory();
}

void UInventoryWidget::ReturnHandGridToInventory()
{
	AActor* Pawn = GetOwningPlayerPawn();
	for (FHandCell& Cell : HandCells)
	{
		if (Cell.IsEmpty())
		{
			continue;
		}
		int32 Remaining = 0;
		if (Pawn)
		{
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
				Pawn, Cell.ItemID, Cell.Count, Remaining);
		}
		else
		{
			Remaining = Cell.Count;
		}
		if (Remaining > 0)
		{
			SpawnHeldOverflow(Cell.ItemID, Remaining);
		}
		Cell = FHandCell();
	}
	RefreshHandCrafting();
	RefreshFromInventory();
	if (HandRecipeBook)
	{
		HandRecipeBook->RefreshBook();
	}
}

void UInventoryWidget::SelectHandRecipe(const FName RecipeId)
{
	const FCraftingRecipe* Recipe = FCraftingRecipeRegistry::Get().FindById(RecipeId);
	if (!Recipe || Recipe->Station != ECraftStation::Hand)
	{
		return;
	}

	AActor* Pawn = GetOwningPlayerPawn();
	if (!Pawn)
	{
		return;
	}

	ReturnHandGridToInventory();
	if (!HandRecipeBook || !HandRecipeBook->CanCraftRecipe(*Recipe))
	{
		return;
	}

	HandCells.Init(FHandCell(), 4);
	bool bFailed = false;
	auto PlaceIngredient = [this, Pawn, &bFailed](const int32 CellIndex, const int32 ItemID)
	{
		if (bFailed || !HandCells.IsValidIndex(CellIndex))
		{
			return;
		}
		if (UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById(Pawn, ItemID, 1) < 1)
		{
			bFailed = true;
			return;
		}
		HandCells[CellIndex].ItemID = ItemID;
		HandCells[CellIndex].Count = 1;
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
		for (int32 Row = 0; Row < Pattern.Num() && Row < 2; ++Row)
		{
			for (int32 Column = 0; Column < Pattern[Row].Len() && Column < 2; ++Column)
			{
				const TCHAR Character = Pattern[Row][Column];
				if (Character == TEXT(' ') || Character == TEXT('\t'))
				{
					continue;
				}
				if (const int32* ItemID = Recipe->Key.Find(Character))
				{
					PlaceIngredient(Row * 2 + Column, *ItemID);
				}
			}
		}
	}

	if (bFailed)
	{
		ReturnHandGridToInventory();
		return;
	}

	RefreshHandCrafting();
	RefreshFromInventory();
	if (HandRecipeBook)
	{
		HandRecipeBook->RefreshBook();
	}
}

void UInventoryWidget::ReturnHeldStack()
{
	if (HeldItemCount <= 0)
	{
		return;
	}

	AActor* Pawn = GetOwningPlayerPawn();
	int32 Remaining = 0;
	if (Pawn)
	{
		UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
			Pawn, HeldItemID, HeldItemCount, Remaining);
	}
	if (Remaining > 0)
	{
		SpawnHeldOverflow(HeldItemID, Remaining);
	}

	HeldItemID = 0;
	HeldItemCount = 0;
	if (DragGhost)
	{
		DragGhost->SetVisibility(ESlateVisibility::Collapsed);
	}
	UQuickSlotsInventorySystem::RefreshPlayerQuickSlotHud(Pawn);
	RefreshFromInventory();
}

void UInventoryWidget::SpawnHeldOverflow(const int32 ItemID, const int32 Count)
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

void UInventoryWidget::BeginSlotDrag(const int32 SlotIndex)
{
	if (HeldItemCount > 0)
	{
		return;
	}

	const FQuickSlotData Source = UQuickSlotsInventorySystem::GetQuickSlotData(SlotIndex);
	if (Source.IsEmpty())
	{
		return;
	}

	DragSourceSlot = SlotIndex;
	if (DragGhost)
	{
		if (DragGhostIcon)
		{
			DragGhostIcon->SetBrushFromTexture(
				FItemRegistry::Get().GetIcon(Source.ItemID), false);
		}
		if (DragGhostCount)
		{
			DragGhostCount->SetText(FText::FromString(
				FString::Printf(TEXT("×%d"), Source.ItemCount)));
		}
		DragGhost->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UInventoryWidget::UpdateSlotDrag(const FVector2D& ScreenPosition)
{
	if (DragSourceSlot == INDEX_NONE || !DragGhost || !RootCanvas)
	{
		return;
	}
	const FGeometry& RootGeometry = RootCanvas->GetCachedGeometry();
	if (RootGeometry.GetAbsoluteSize().X <= 0.f)
	{
		return;
	}
	const FVector2D Local = RootGeometry.AbsoluteToLocal(ScreenPosition);
	if (UCanvasPanelSlot* GhostSlot = Cast<UCanvasPanelSlot>(DragGhost->Slot))
	{
		GhostSlot->SetPosition(Local - FVector2D(31.f, 31.f));
	}
}

void UInventoryWidget::EndSlotDrag(const FVector2D& ScreenPosition)
{
	if (DragSourceSlot == INDEX_NONE)
	{
		return;
	}

	const int32 SourceIndex = DragSourceSlot;
	DragSourceSlot = INDEX_NONE;
	if (DragGhost)
	{
		DragGhost->SetVisibility(ESlateVisibility::Collapsed);
	}

	UInventorySlotWidget* Target = FindSlotUnder(ScreenPosition);
	if (!Target || Target->GetSlotIndex() == SourceIndex)
	{
		RefreshFromInventory();
		return;
	}
	const int32 TargetIndex = Target->GetSlotIndex();

	FQuickSlotData Source = UQuickSlotsInventorySystem::GetQuickSlotData(SourceIndex);
	FQuickSlotData Dest = UQuickSlotsInventorySystem::GetQuickSlotData(TargetIndex);
	if (Source.IsEmpty())
	{
		RefreshFromInventory();
		return;
	}

	if (Dest.IsEmpty())
	{
		UQuickSlotsInventorySystem::SetQuickSlotData(TargetIndex, Source);
		FQuickSlotData Empty;
		Empty.MaxStackSize = 64;
		UQuickSlotsInventorySystem::SetQuickSlotData(SourceIndex, Empty);
	}
	else if (Dest.ItemID == Source.ItemID)
	{
		const int32 Move = FMath::Min(Source.ItemCount, 64 - Dest.ItemCount);
		if (Move > 0)
		{
			Dest.ItemCount += Move;
			Source.ItemCount -= Move;
			if (Source.ItemCount <= 0)
			{
				Source = FQuickSlotData();
				Source.MaxStackSize = 64;
			}
			UQuickSlotsInventorySystem::SetQuickSlotData(TargetIndex, Dest);
			UQuickSlotsInventorySystem::SetQuickSlotData(SourceIndex, Source);
		}
	}
	else
	{
		UQuickSlotsInventorySystem::SetQuickSlotData(TargetIndex, Source);
		UQuickSlotsInventorySystem::SetQuickSlotData(SourceIndex, Dest);
	}

	UQuickSlotsInventorySystem::RefreshPlayerQuickSlotHud(GetOwningPlayerPawn());
	RefreshFromInventory();
}

void UInventoryWidget::RefreshFromInventory()
{
	const TArray<FQuickSlotData> Slots = UQuickSlotsInventorySystem::GetAllQuickSlots();

	UUserWidget* QuickSlotsWidget = UQuickSlotsInventorySystem::ResolveQuickSlotsWidget(GetOwningPlayerPawn());
	const int32 SelectedIndex = QuickSlotsWidget
		? UQuickSlotsInventorySystem::GetSelectedQuickSlotIndex(QuickSlotsWidget)
		: 0;

	for (int32 Index = 0; Index < SlotWidgets.Num(); ++Index)
	{
		const FQuickSlotData Data = Slots.IsValidIndex(Index) ? Slots[Index] : FQuickSlotData();
		SlotWidgets[Index]->SetStack(Data, Index == SelectedIndex);
	}

	uint32 InventoryHash = 2166136261u;
	for (const FQuickSlotData& Data : Slots)
	{
		InventoryHash = (InventoryHash ^ static_cast<uint32>(Data.ItemID)) * 16777619u;
		InventoryHash = (InventoryHash ^ static_cast<uint32>(Data.ItemCount)) * 16777619u;
	}
	if (HandRecipeBook && InventoryHash != LastBookInventorySignature)
	{
		LastBookInventorySignature = InventoryHash;
		HandRecipeBook->RefreshBook();
	}

	if (SelectedName)
	{
		const FQuickSlotData Selected = Slots.IsValidIndex(SelectedIndex)
			? Slots[SelectedIndex]
			: FQuickSlotData();
		SelectedName->SetText(Selected.IsEmpty()
			? LOCTEXT("InventoryEmpty", "EMPTY")
			: FItemRegistry::Get().GetDisplayName(Selected.ItemID));
	}

	if (HandCellWidgets.Num() == 4)
	{
		RefreshHandCrafting();
	}

	RefreshVitals();
}

void UInventoryWidget::RefreshVitals()
{
	APawn* Pawn = GetOwningPlayerPawn();
	const UPlayerVitalSystem* Vitals = Pawn
		? Pawn->FindComponentByClass<UPlayerVitalSystem>()
		: nullptr;
	if (!Vitals)
	{
		if (HealthText) HealthText->SetText(LOCTEXT("InventoryNoVitals", "HP —"));
		if (StaminaText) StaminaText->SetText(LOCTEXT("InventoryNoStamina", "STAMINA —"));
		if (ArmorText) ArmorText->SetText(LOCTEXT("InventoryNoArmor", "ARMOR —"));
		if (LevelText) LevelText->SetText(LOCTEXT("InventoryNoLevel", "LEVEL —"));
		return;
	}

	if (HealthText)
	{
		HealthText->SetText(FText::Format(
			LOCTEXT("InventoryHealth", "HP {0} / {1}"),
			FText::AsNumber(FMath::RoundToInt(Vitals->CurrentHealth)),
			FText::AsNumber(FMath::RoundToInt(Vitals->MaxHealth))));
	}
	if (StaminaText)
	{
		// The actual sprint resource lives on the Blueprint character; GAS stamina is the
		// fallback when the BP does not expose a meter.
		const float StaminaPercent = Vitals->GetSprintMeterPercent();
		StaminaText->SetText(FText::Format(
			LOCTEXT("InventoryStamina", "STAMINA {0} / {1}"),
			FText::AsNumber(FMath::RoundToInt(StaminaPercent * Vitals->MaxStamina)),
			FText::AsNumber(FMath::RoundToInt(Vitals->MaxStamina))));
	}
	if (ArmorText)
	{
		ArmorText->SetText(FText::Format(
			LOCTEXT("InventoryArmor", "ARMOR {0}"),
			FText::AsNumber(FMath::RoundToInt(Vitals->GetArmorValue()))));
	}
	if (LevelText)
	{
		LevelText->SetText(FText::Format(
			LOCTEXT("InventoryLevel", "LEVEL {0}  ·  XP {1} / {2}"),
			FText::AsNumber(Vitals->Level),
			FText::AsNumber(Vitals->CurrentXP),
			FText::AsNumber(Vitals->XPToNextLevel)));
	}
}

void UInventoryWidget::UpdateThreat(const float DeltaTime)
{
	APawn* Pawn = GetOwningPlayerPawn();
	if (!Pawn || !GetWorld())
	{
		bThreatActive = false;
		CurrentThreatAlpha = 0.0f;
		if (ThreatBorder && !FMath::IsNearlyEqual(LastAppliedThreatAlpha, 0.0f, 0.002f))
		{
			ThreatBorder->SetBrushColor(FLinearColor(0.91f, 0.64f, 0.24f, 0.0f));
			LastAppliedThreatAlpha = 0.0f;
		}
		return;
	}

	const float BlockScale = [this]()
	{
		if (const AWorldGenerator* WorldGenerator = ResolveWorldGenerator())
		{
			return FMath::Max(WorldGenerator->BlockScale, 1.0f);
		}
		return 100.0f;
	}();

	float NearestBlocks = TNumericLimits<float>::Max();
	for (TActorIterator<AMobCharacter> It(GetWorld()); It; ++It)
	{
		const AMobCharacter* Mob = *It;
		if (!Mob || !Mob->bIsAlive || Mob->MobType != EMobType::WeepingAngel)
		{
			continue;
		}
		NearestBlocks = FMath::Min(
			NearestBlocks,
			FVector::Dist(Mob->GetActorLocation(), Pawn->GetActorLocation()) / BlockScale);
	}

	bThreatActive = LamplighterUI::IsThreatInRange(NearestBlocks);
	CurrentThreatAlpha = bThreatActive
		? 0.08f + 0.12f * LamplighterUI::ComputeThreatPulse(GetWorld()->GetTimeSeconds())
		: 0.0f;

	// Slate invalidates paint work on every SetBrushColor; only touch it when the value moved.
	if (ThreatBorder && !FMath::IsNearlyEqual(CurrentThreatAlpha, LastAppliedThreatAlpha, 0.005f))
	{
		ThreatBorder->SetBrushColor(FLinearColor(0.91f, 0.64f, 0.24f, CurrentThreatAlpha));
		LastAppliedThreatAlpha = CurrentThreatAlpha;
	}
}

void UInventoryWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!IsVisible())
	{
		return;
	}

	RefreshAccumulator += InDeltaTime;
	if (RefreshAccumulator >= InventoryRefreshSeconds)
	{
		RefreshAccumulator = 0.0f;
		RefreshFromInventory();
	}

	// The held half-stack follows the cursor even when the mouse is not moving.
	if (HeldItemCount > 0 && DragSourceSlot == INDEX_NONE)
	{
		float MouseX = 0.0f;
		float MouseY = 0.0f;
		if (APlayerController* PC = GetOwningPlayer())
		{
			if (PC->GetMousePosition(MouseX, MouseY))
			{
				UpdateHeldGhost(FVector2D(MouseX, MouseY));
			}
		}
	}

	// The rim pulse is 0.8 Hz; scanning every mob at 10 Hz is plenty.
	ThreatUpdateAccumulator += InDeltaTime;
	if (ThreatUpdateAccumulator >= 0.1f)
	{
		const float ThreatDelta = ThreatUpdateAccumulator;
		ThreatUpdateAccumulator = 0.0f;
		UpdateThreat(ThreatDelta);
	}
}

void UInventoryWidget::HandleCloseClicked()
{
	OnClosed.Broadcast();
}

FReply UInventoryWidget::NativeOnKeyDown(
	const FGeometry& InGeometry,
	const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (LamplighterInputBindings::IsKeyBoundTo(this, ELamplighterInputAction::ClosePanel, Key))
	{
		OnClosed.Broadcast();
		return FReply::Handled();
	}
	if (LamplighterInputBindings::IsKeyBoundTo(this, ELamplighterInputAction::DropItem, Key))
	{
		UQuickSlotsInventorySystem::DropItemFromInventory(GetOwningPlayerPawn());
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE
