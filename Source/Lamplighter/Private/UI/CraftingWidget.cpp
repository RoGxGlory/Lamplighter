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
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Items/ItemRegistry.h"
#include "QuickSlotsInventorySystem.h"
#include "UI/LamplighterUIStyle.h"
#include "WorldGenerator.h"

namespace
{
	constexpr int32 CraftGridCells = 9;
	constexpr float CraftSlotPixels = 56.0f;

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
}

void UCraftingSlotProxy::HandleClicked()
{
	if (Owner.IsValid())
	{
		Owner->HandleSlotClicked(Index, bInventorySlot);
	}
}

TSharedRef<SWidget> UCraftingWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		GridCells.Init(FGridCell(), CraftGridCells);
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UCraftingWidget::BuildLayout()
{
	using namespace LamplighterUI;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = Root;

	UBorder* Scrim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Scrim"));
	Scrim->SetBrushColor(FLinearColor(0.043f, 0.055f, 0.067f, 0.55f));
	if (UCanvasPanelSlot* ScrimSlot = Root->AddChildToCanvas(Scrim))
	{
		ScrimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ScrimSlot->SetOffsets(FMargin(0.f));
	}

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
	Panel->SetBrushColor(Surface());
	Panel->SetPadding(FMargin(30.f, 24.f));
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel))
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

	UHorizontalBox* MainRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MainRow"));
	Box->AddChildToVerticalBox(MainRow);

	UVerticalBox* GridColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("GridColumn"));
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

	UVerticalBox* OutputColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OutputColumn"));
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

	InventoryBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("InventoryBox"));
	if (UVerticalBoxSlot* InventoryBoxSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(InventoryBox)))
	{
		InventoryBoxSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	StatusText = MakeLabel(
		WidgetTree,
		TEXT("Status"),
		LOCTEXT("CraftHint", "CLIQUEZ UN OBJET POUR LE PLACER"),
		MonoFont(10),
		Ash());
	if (UVerticalBoxSlot* StatusSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(StatusText)))
	{
		StatusSlot->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
	}

	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Buttons"));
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

UButton* UCraftingWidget::MakeSlotButton(
	const int32 Index,
	const bool bInventorySlot,
	const FGridCell& Cell)
{
	using namespace LamplighterUI;

	UButton* Button = WidgetTree->ConstructWidget<UButton>();
	Button->SetBackgroundColor(Raised());

	UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>();
	Button->AddChild(Overlay);

	if (!Cell.IsEmpty())
	{
		UImage* Icon = WidgetTree->ConstructWidget<UImage>();
		if (UTexture2D* Texture = FItemRegistry::Get().GetIcon(Cell.ItemID))
		{
			Icon->SetBrushFromTexture(Texture, false);
		}
		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
		IconSize->SetWidthOverride(32.f);
		IconSize->SetHeightOverride(32.f);
		IconSize->SetContent(Icon);
		if (UOverlaySlot* IconSlot = Overlay->AddChildToOverlay(IconSize))
		{
			IconSlot->SetHorizontalAlignment(HAlign_Center);
			IconSlot->SetVerticalAlignment(VAlign_Center);
		}

		if (Cell.Count > 1)
		{
			UTextBlock* CountText = MakeLabel(
				WidgetTree, NAME_None, CellCountText(Cell.Count), MonoFont(10), Sodium());
			CountText->SetJustification(ETextJustify::Right);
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
		UTextBlock* EmptyMark = MakeLabel(
			WidgetTree, NAME_None, FText::FromString(TEXT("·")), MonoFont(18), Ash());
		if (UOverlaySlot* EmptySlot = Overlay->AddChildToOverlay(EmptyMark))
		{
			EmptySlot->SetHorizontalAlignment(HAlign_Center);
			EmptySlot->SetVerticalAlignment(VAlign_Center);
		}
	}

	UCraftingSlotProxy* Proxy = NewObject<UCraftingSlotProxy>(this);
	Proxy->Owner = this;
	Proxy->Index = Index;
	Proxy->bInventorySlot = bInventorySlot;
	SlotProxies.Add(Proxy);
	Button->OnClicked.AddDynamic(Proxy, &UCraftingSlotProxy::HandleClicked);
	return Button;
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
	Size->SetContent(MakeSlotButton(Index, bInventorySlot, Cell));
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
	// Destroy the old buttons before releasing their proxies, then rebuild both grids.
	if (GridBox)
	{
		GridBox->ClearChildren();
	}
	if (InventoryBox)
	{
		InventoryBox->ClearChildren();
	}
	SlotProxies.Reset();
	if (GridCells.Num() != CraftGridCells)
	{
		GridCells.Init(FGridCell(), CraftGridCells);
	}
	RefreshGrid();
	RefreshInventory();
	RefreshOutput();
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

		if (!PlaceItemInGrid(EmptyCell, QuickSlot.ItemID, 1))
		{
			if (StatusText)
			{
				StatusText->SetText(LOCTEXT("CraftTakeFailed", "OBJET INDISPONIBLE"));
			}
			return;
		}

		if (StatusText)
		{
			StatusText->SetText(LOCTEXT("CraftPlaced", "OBJET PLACÉ"));
		}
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
	ReturnAllGridItems();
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
		Mode.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void UCraftingWidget::HideCraftingTable()
{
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

	if (!IsVisible())
	{
		return;
	}

	RefreshAccumulator += InDeltaTime;
	if (RefreshAccumulator >= 0.5f)
	{
		RefreshAccumulator = 0.0f;
		// Only rebuild when the inventory actually changed; rebuilding every 0.5 s would
		// destroy the button under the cursor and can swallow a click.
		if (ComputeInventorySignature() != LastInventorySignature)
		{
			RefreshAll();
		}
	}
}

#undef LOCTEXT_NAMESPACE
