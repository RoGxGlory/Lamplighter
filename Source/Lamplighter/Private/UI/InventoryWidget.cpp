#include "UI/InventoryWidget.h"

#include "Blueprint/WidgetTree.h"
#include "ChunkActor.h"
#include "Components/Border.h"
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
#include "EngineUtils.h"
#include "MobCharacter.h"
#include "PlayerVitalSystem.h"
#include "QuickSlotsInventorySystem.h"
#include "Items/ItemRegistry.h"
#include "UI/LamplighterUIStyle.h"
#include "UI/ThreatRules.h"
#include "WorldGenerator.h"

#define LOCTEXT_NAMESPACE "LamplighterUI"

namespace
{
	constexpr float InventoryRefreshSeconds = 0.25f;
}

UInventoryWidget::UInventoryWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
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

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	WidgetTree->RootWidget = Root;

	// Dimmed, not blacked out: the room must stay readable while the inventory is open.
	UBorder* Scrim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Scrim"));
	Scrim->SetBrushColor(FLinearColor(0.043f, 0.055f, 0.067f, 0.55f));
	Scrim->SetPadding(FMargin(0.f));
	if (UCanvasPanelSlot* ScrimSlot = Root->AddChildToCanvas(Scrim))
	{
		ScrimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		ScrimSlot->SetOffsets(FMargin(0.f));
		ScrimSlot->SetAlignment(FVector2D(0.f, 0.f));
	}

	// Warm 6 px rim lives behind the panel and is transparent until an Angel is close.
	ThreatBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ThreatBorder"));
	ThreatBorder->SetBrushColor(FLinearColor(0.91f, 0.64f, 0.24f, 0.f));
	ThreatBorder->SetPadding(FMargin(6.f));
	if (UCanvasPanelSlot* ThreatSlot = Root->AddChildToCanvas(ThreatBorder))
	{
		ThreatSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		ThreatSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		ThreatSlot->SetAutoSize(true);
	}

	UBorder* PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
	PanelBorder->SetBrushColor(Surface());
	PanelBorder->SetPadding(FMargin(36.f, 30.f));
	ThreatBorder->SetContent(PanelBorder);
	Panel = PanelBorder;

	UVerticalBox* PanelBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PanelBox"));
	PanelBorder->SetContent(PanelBox);

	// Sodium rail.
	USizeBox* RailSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RailSize"));
	RailSize->SetHeightOverride(2.f);
	UBorder* Rail = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Rail"));
	Rail->SetBrushColor(Sodium());
	Rail->SetPadding(FMargin(0.f));
	RailSize->SetContent(Rail);
	PanelBox->AddChildToVerticalBox(RailSize);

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
	PanelBox->AddChildToVerticalBox(Title);

	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Body"));
	if (UVerticalBoxSlot* BodySlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Body)))
	{
		BodySlot->SetPadding(FMargin(0.f, 22.f, 0.f, 0.f));
	}

	// 3x3 live quick slots.
	UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass(), TEXT("Grid"));
	Grid->SetSlotPadding(FMargin(3.f));
	if (UHorizontalBoxSlot* GridSlot = Cast<UHorizontalBoxSlot>(Body->AddChildToHorizontalBox(Grid)))
	{
		GridSlot->SetVerticalAlignment(VAlign_Top);
	}

	for (int32 Index = 0; Index < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++Index)
	{
		UBorder* SlotBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName(*FString::Printf(TEXT("Slot%d"), Index)));
		SlotBorder->SetBrushColor(Raised());
		SlotBorder->SetPadding(FMargin(4.f));
		SlotBorders.Add(SlotBorder);

		USizeBox* SlotSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(*FString::Printf(TEXT("SlotSize%d"), Index)));
		SlotSize->SetWidthOverride(62.f);
		SlotSize->SetHeightOverride(62.f);
		SlotSize->SetContent(SlotBorder);

		if (UUniformGridSlot* GridSlot = Grid->AddChildToUniformGrid(SlotSize, Index / 3, Index % 3))
		{
			GridSlot->SetHorizontalAlignment(HAlign_Center);
			GridSlot->SetVerticalAlignment(VAlign_Center);
		}

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), FName(*FString::Printf(TEXT("SlotOverlay%d"), Index)));
		SlotBorder->SetContent(Overlay);

		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), FName(*FString::Printf(TEXT("SlotIcon%d"), Index)));
		Icon->SetVisibility(ESlateVisibility::Hidden);
		if (UOverlaySlot* IconSlot = Overlay->AddChildToOverlay(Icon))
		{
			IconSlot->SetHorizontalAlignment(HAlign_Fill);
			IconSlot->SetVerticalAlignment(VAlign_Fill);
			IconSlot->SetPadding(FMargin(3.f));
		}
		SlotIcons.Add(Icon);

		UTextBlock* Key = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(*FString::Printf(TEXT("SlotKey%d"), Index)));
		Key->SetText(FText::AsNumber(Index + 1));
		Key->SetFont(MonoFont(8));
		Key->SetColorAndOpacity(FSlateColor(Ash()));
		if (UOverlaySlot* KeySlot = Overlay->AddChildToOverlay(Key))
		{
			KeySlot->SetHorizontalAlignment(HAlign_Left);
			KeySlot->SetVerticalAlignment(VAlign_Top);
		}

		UTextBlock* Count = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(*FString::Printf(TEXT("SlotCount%d"), Index)));
		Count->SetFont(MonoFont(9));
		Count->SetColorAndOpacity(FSlateColor(Bone()));
		if (UOverlaySlot* CountSlot = Overlay->AddChildToOverlay(Count))
		{
			CountSlot->SetHorizontalAlignment(HAlign_Right);
			CountSlot->SetVerticalAlignment(VAlign_Bottom);
		}
		SlotCounts.Add(Count);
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
	Hint->SetText(LOCTEXT("InventoryHint", "Tab pour fermer  ·  le monde continue"));
	Hint->SetFont(MonoFont(9));
	Hint->SetColorAndOpacity(FSlateColor(Ash()));
	if (UVerticalBoxSlot* HintSlot = Cast<UVerticalBoxSlot>(PanelBox->AddChildToVerticalBox(Hint)))
	{
		HintSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	RefreshFromInventory();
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

void UInventoryWidget::RefreshFromInventory()
{
	const TArray<FQuickSlotData> Slots = UQuickSlotsInventorySystem::GetAllQuickSlots();

	UUserWidget* QuickSlotsWidget = UQuickSlotsInventorySystem::ResolveQuickSlotsWidget(GetOwningPlayerPawn());
	const int32 SelectedIndex = QuickSlotsWidget
		? UQuickSlotsInventorySystem::GetSelectedQuickSlotIndex(QuickSlotsWidget)
		: 0;

	for (int32 Index = 0; Index < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++Index)
	{
		if (!SlotBorders.IsValidIndex(Index)
			|| !SlotIcons.IsValidIndex(Index)
			|| !SlotCounts.IsValidIndex(Index))
		{
			break;
		}

		const FQuickSlotData Data = Slots.IsValidIndex(Index) ? Slots[Index] : FQuickSlotData();
		const bool bEmpty = Data.IsEmpty();
		const bool bSelected = Index == SelectedIndex;

		SlotBorders[Index]->SetBrushColor(bSelected ? LamplighterUI::Sodium() : LamplighterUI::Raised());

		if (bEmpty)
		{
			SlotIcons[Index]->SetVisibility(ESlateVisibility::Hidden);
			SlotCounts[Index]->SetText(FText::GetEmpty());
		}
		else
		{
			UTexture2D* Icon = FItemRegistry::Get().GetIcon(Data.ItemID);
			if (!Icon && Data.BlockID != 0)
			{
				Icon = AChunkActor::GetBlockIconTexture(Data.BlockID);
			}
			if (Icon)
			{
				SlotIcons[Index]->SetBrushFromTexture(Icon, false);
				SlotIcons[Index]->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			else
			{
				SlotIcons[Index]->SetVisibility(ESlateVisibility::Hidden);
			}
			SlotCounts[Index]->SetText(FText::AsNumber(Data.ItemCount));
		}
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
		StaminaText->SetText(FText::Format(
			LOCTEXT("InventoryStamina", "STAMINA {0} / {1}"),
			FText::AsNumber(FMath::RoundToInt(Vitals->CurrentStamina)),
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

	// The rim pulse is 0.8 Hz; scanning every mob at 10 Hz is plenty.
	ThreatUpdateAccumulator += InDeltaTime;
	if (ThreatUpdateAccumulator >= 0.1f)
	{
		const float ThreatDelta = ThreatUpdateAccumulator;
		ThreatUpdateAccumulator = 0.0f;
		UpdateThreat(ThreatDelta);
	}
}

#undef LOCTEXT_NAMESPACE
