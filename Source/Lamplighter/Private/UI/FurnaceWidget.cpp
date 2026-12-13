#include "UI/FurnaceWidget.h"

#define LOCTEXT_NAMESPACE "FurnaceWidget"

#include "Blueprint/WidgetTree.h"
#include "ChunkActor.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "CraftingSmeltingSystem.h"
#include "GameFramework/PlayerController.h"
#include "Input/LamplighterInputBindings.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "Items/ItemRegistry.h"
#include "UI/LamplighterUIStyle.h"
#include "UI/UiKit.h"
#include "WorldGenerator.h"

namespace
{
	FText ItemStackText(const int32 ItemID, const int32 Count)
	{
		if (ItemID <= 0 || Count <= 0)
		{
			return FText::GetEmpty();
		}
		return FText::FromString(FString::Printf(
			TEXT("%s  ×%d"),
			*FItemRegistry::Get().GetDisplayName(ItemID).ToString(),
			Count));
	}

	UTextBlock* MakeFurnaceLabel(UWidgetTree* Tree, const TCHAR* Name, const FText& Text, const FLinearColor& Color)
	{
		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Label->SetText(Text);
		Label->SetFont(LamplighterUI::MonoFont(10));
		Label->SetColorAndOpacity(FSlateColor(Color));
		return Label;
	}

	UTextBlock* MakeFurnaceValue(UWidgetTree* Tree, const TCHAR* Name)
	{
		UTextBlock* Value = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Value->SetFont(LamplighterUI::MonoFont(14));
		Value->SetColorAndOpacity(FSlateColor(LamplighterUI::Bone()));
		return Value;
	}

	UButton* MakeFurnaceButton(UWidgetTree* Tree, const TCHAR* Name, const FText& Text)
	{
		UButton* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		Button->SetBackgroundColor(LamplighterUI::Raised());
		UTextBlock* Label = Tree->ConstructWidget<UTextBlock>();
		Label->SetText(Text);
		Label->SetFont(LamplighterUI::MonoFont(11));
		Label->SetColorAndOpacity(FSlateColor(LamplighterUI::Bone()));
		Button->AddChild(Label);
		return Button;
	}
}

TSharedRef<SWidget> UFurnaceWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UFurnaceWidget::BuildLayout()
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
	ApplyPanelSkin(Panel, PanelSkin::Slim, FMargin(PanelSkin::SlimMargin));
	Panel->SetPadding(FMargin(36.f, 32.f));
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetAutoSize(true);
	}

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PanelBox"));
	Panel->SetContent(Box);

	UTextBlock* Kicker = MakeFurnaceLabel(WidgetTree, TEXT("Kicker"),
		LOCTEXT("FurnaceKicker", "FIELD KIT"), Ash());
	if (UVerticalBoxSlot* KickerSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Kicker)))
	{
		KickerSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Title"));
	Title->SetText(LOCTEXT("FurnaceTitle", "FOURNAGE"));
	Title->SetFont(DisplayFont(26, 36));
	Title->SetColorAndOpacity(FSlateColor(Bone()));

	UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("TitleRow"));
	Box->AddChildToVerticalBox(TitleRow);
	if (UTexture2D* FurnaceIcon = AChunkActor::GetBlockIconTexture(
		static_cast<int32>(EBlockType::Furnace)))
	{
		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(), TEXT("FurnaceIconSize"));
		IconSize->SetWidthOverride(22.0f);
		IconSize->SetHeightOverride(22.0f);
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(
			UImage::StaticClass(), TEXT("FurnaceIcon"));
		Icon->SetBrushFromTexture(FurnaceIcon, false);
		IconSize->SetContent(Icon);
		if (UHorizontalBoxSlot* IconSlot = Cast<UHorizontalBoxSlot>(
			TitleRow->AddChildToHorizontalBox(IconSize)))
		{
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
		}
	}
	if (UHorizontalBoxSlot* TitleSlot = Cast<UHorizontalBoxSlot>(
		TitleRow->AddChildToHorizontalBox(Title)))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}
	UButton* HeaderClose = MakeCloseButton(WidgetTree, TEXT("FurnaceHeaderClose"));
	HeaderClose->OnClicked.AddDynamic(this, &UFurnaceWidget::HandleClose);
	if (UHorizontalBoxSlot* CloseSlot = Cast<UHorizontalBoxSlot>(
		TitleRow->AddChildToHorizontalBox(HeaderClose)))
	{
		CloseSlot->SetHorizontalAlignment(HAlign_Right);
		CloseSlot->SetVerticalAlignment(VAlign_Center);
	}

	auto AddRow = [this, Box](const TCHAR* LabelName, const FText& LabelText, TObjectPtr<UTextBlock>& OutValue)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Row)))
		{
			RowSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
		}
		UTextBlock* Label = MakeFurnaceLabel(WidgetTree, LabelName, LabelText, Ash());
		if (UHorizontalBoxSlot* LabelSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(Label)))
		{
			LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			LabelSlot->SetVerticalAlignment(VAlign_Center);
		}
		OutValue = MakeFurnaceValue(WidgetTree, *FString::Printf(TEXT("%sValue"), LabelName));
		if (UHorizontalBoxSlot* ValueSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(OutValue)))
		{
			ValueSlot->SetHorizontalAlignment(HAlign_Right);
			ValueSlot->SetVerticalAlignment(VAlign_Center);
		}
	};

	AddRow(TEXT("InputLabel"), LOCTEXT("FurnaceInput", "MINERAI"), InputText);
	AddRow(TEXT("FuelLabel"), LOCTEXT("FurnaceFuel", "CARBURANT"), FuelText);
	AddRow(TEXT("OutputLabel"), LOCTEXT("FurnaceOutput", "SORTIE"), OutputText);

	CookBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("CookBar"));
	CookBar->SetWidgetStyle(MakeProgressBarStyle());
	CookBar->SetPercent(0.0f);
	CookBar->SetFillColorAndOpacity(Sodium());
	USizeBox* CookSize = WidgetTree->ConstructWidget<USizeBox>(
		USizeBox::StaticClass(), TEXT("CookBarSize"));
	CookSize->SetHeightOverride(6.f);
	CookSize->SetContent(CookBar);
	if (UVerticalBoxSlot* CookSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(CookSize)))
	{
		CookSlot->SetPadding(FMargin(0.f, 14.f, 0.f, 0.f));
	}

	StatusText = MakeFurnaceLabel(WidgetTree, TEXT("Status"), FText::GetEmpty(), Ash());
	if (UVerticalBoxSlot* StatusSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(StatusText)))
	{
		StatusSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
	}

	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Buttons"));
	if (UVerticalBoxSlot* ButtonsSlot = Cast<UVerticalBoxSlot>(Box->AddChildToVerticalBox(Buttons)))
	{
		ButtonsSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	CollectButton = MakeTextButton(
		WidgetTree,
		TEXT("CollectButton"),
		LOCTEXT("FurnaceCollect", "RÉCUPÉRER"),
		MonoFont(11));
	CollectButton->OnClicked.AddDynamic(this, &UFurnaceWidget::HandleCollect);
	if (UHorizontalBoxSlot* CollectSlot = Cast<UHorizontalBoxSlot>(Buttons->AddChildToHorizontalBox(CollectButton)))
	{
		CollectSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
	}

	CloseButton = MakeTextButton(
		WidgetTree,
		TEXT("CloseButton"),
		LOCTEXT("FurnaceClose", "FERMER"),
		MonoFont(11),
		TEXT("ui_close"));
	CloseButton->OnClicked.AddDynamic(this, &UFurnaceWidget::HandleClose);
	Buttons->AddChildToHorizontalBox(CloseButton);
}

void UFurnaceWidget::ShowFurnace(AWorldGenerator* Generator, const FIntVector& Voxel)
{
	FurnaceGenerator = Generator;
	FurnaceVoxel = Voxel;
	SetVisibility(ESlateVisibility::Visible);
	RefreshAccumulator = 0.0f;
	RefreshFromFurnace();

	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
}

void UFurnaceWidget::HideFurnace()
{
	SetVisibility(ESlateVisibility::Collapsed);
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeGameOnly Mode;
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = false;
	}
}

void UFurnaceWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!IsVisible())
	{
		return;
	}

	RefreshAccumulator += InDeltaTime;
	if (RefreshAccumulator >= 0.25f)
	{
		RefreshAccumulator = 0.0f;
		RefreshFromFurnace();
	}
}

void UFurnaceWidget::RefreshFromFurnace()
{
	AWorldGenerator* Generator = FurnaceGenerator.Get();
	UCraftingSmeltingSystem* Smelting = Generator ? Generator->CraftingSmeltingSystem : nullptr;
	if (!Smelting)
	{
		if (InputText) InputText->SetText(FText::FromString(TEXT("—")));
		if (FuelText) FuelText->SetText(FText::FromString(TEXT("—")));
		if (OutputText) OutputText->SetText(FText::FromString(TEXT("—")));
		if (StatusText) StatusText->SetText(LOCTEXT("FurnaceNoSystem", "FOUR INDISPONIBLE"));
		if (CookBar) CookBar->SetPercent(0.0f);
		return;
	}

	const FItemFurnaceState* FurnaceState = Smelting->FindItemFurnace(FurnaceVoxel);
	const FItemFurnaceState EmptyState;
	const FItemFurnaceState& State = FurnaceState ? *FurnaceState : EmptyState;

	if (InputText)
	{
		InputText->SetText(State.InputCount > 0
			? ItemStackText(State.InputID, State.InputCount)
			: LOCTEXT("FurnaceEmpty", "VIDE"));
	}
	if (FuelText)
	{
		FuelText->SetText(State.FuelCount > 0
			? ItemStackText(State.FuelID, State.FuelCount)
			: LOCTEXT("FurnaceEmpty", "VIDE"));
	}
	if (OutputText)
	{
		OutputText->SetText(State.OutputCount > 0
			? ItemStackText(State.OutputID, State.OutputCount)
			: LOCTEXT("FurnaceEmpty", "VIDE"));
	}

	const float CookTime = FMath::Max(0.1f, Smelting->DefaultCookTimeSeconds);
	if (CookBar)
	{
		CookBar->SetPercent(FMath::Clamp(State.CookProgress / CookTime, 0.0f, 1.0f));
	}
	if (StatusText)
	{
		if (State.BurnRemaining > 0.0f)
		{
			StatusText->SetText(FText::FromString(FString::Printf(
				TEXT("FLAMME %.0f s  ·  FOURNAISE ACTIVE"),
				State.BurnRemaining)));
		}
		else
		{
			StatusText->SetText(LOCTEXT("FurnaceIdle", "FOURNAISE EN ATTENTE DE CARBURANT"));
		}
	}
}

void UFurnaceWidget::HandleCollect()
{
	if (AWorldGenerator* Generator = FurnaceGenerator.Get())
	{
		Generator->ServiceFurnaceFromInventoryAtVoxel(GetOwningPlayerPawn(), FurnaceVoxel);
		RefreshFromFurnace();
	}
}

void UFurnaceWidget::HandleClose()
{
	HideFurnace();
}

FReply UFurnaceWidget::NativeOnKeyDown(
	const FGeometry& InGeometry,
	const FKeyEvent& InKeyEvent)
{
	if (LamplighterInputBindings::IsKeyBoundTo(
		this, ELamplighterInputAction::ClosePanel, InKeyEvent.GetKey()))
	{
		HideFurnace();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE
