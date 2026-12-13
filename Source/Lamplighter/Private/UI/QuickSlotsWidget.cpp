#include "UI/QuickSlotsWidget.h"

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
#include "Items/ItemRegistry.h"
#include "QuickSlotsInventorySystem.h"
#include "UI/GameplayPlayerController.h"
#include "UI/LamplighterUIStyle.h"
#include "UObject/UObjectIterator.h"
#include "VoxelDataTypes.h"

namespace
{
	constexpr float SlotSize = 48.0f;
	constexpr float SlotGap = 2.0f;
	constexpr float BarBottomInset = 24.0f;
	constexpr float RingWidth = 2.0f;
	constexpr float IconSize = 34.0f;
	constexpr float NameBottomInset = 100.0f;
	constexpr float RefreshSeconds = 0.15f;
	constexpr float BreathPeriodSeconds = 4.0f;
	constexpr float BreathAmplitude = 0.008f;

	FText QuickSlotItemName(const FQuickSlotData& Data)
	{
		if (Data.ItemCount <= 0)
		{
			return FText::GetEmpty();
		}
		if (Data.ItemID > 0)
		{
			return FItemRegistry::Get().GetDisplayName(Data.ItemID);
		}
		if (Data.BlockID > 0)
		{
			return FText::FromString(FBlockHelpers::GetBlockDisplayName(Data.BlockID));
		}
		return FText::GetEmpty();
	}
}

UQuickSlotsWidget::UQuickSlotsWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// The HUD is presentation only: never steal a click from the game.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> UQuickSlotsWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UQuickSlotsWidget::BuildLayout()
{
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("QuickSlotHudCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	// Selected item name, one line above the bar.
	SelectedNameText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("ItemName"));
	SelectedNameText->SetFont(LamplighterUI::MonoFont(12));
	SelectedNameText->SetColorAndOpacity(FSlateColor(LamplighterUI::Bone() * 0.85f));
	SelectedNameText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	SelectedNameText->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
	SelectedNameText->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* NameSlot = RootCanvas->AddChildToCanvas(SelectedNameText))
	{
		NameSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		NameSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		NameSlot->SetPosition(FVector2D(0.0f, -NameBottomInset));
		NameSlot->SetAutoSize(true);
		NameSlot->SetZOrder(2);
	}

	SlotBar = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("SlotBar"));
	SlotBar->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));

	// Subtle 1 px framed plaque so the hotbar reads on bright terrain without a glow.
	UBorder* BackdropEdge = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("SlotBarBackdrop"));
	BackdropEdge->SetBrushColor(LamplighterUI::Raised() * 0.55f);
	BackdropEdge->SetPadding(FMargin(1.0f));

	UBorder* BackdropFill = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("SlotBarFill"));
	BackdropFill->SetBrushColor(LamplighterUI::Surface() * 0.78f);
	BackdropFill->SetPadding(FMargin(6.0f));
	BackdropFill->SetContent(SlotBar);
	BackdropEdge->SetContent(BackdropFill);

	if (UCanvasPanelSlot* BarSlot = RootCanvas->AddChildToCanvas(BackdropEdge))
	{
		BarSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		BarSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		BarSlot->SetPosition(FVector2D(0.0f, -BarBottomInset));
		BarSlot->SetAutoSize(true);
		BarSlot->SetZOrder(3);
	}

	ItemImages.Reserve(UQuickSlotsInventorySystem::NUM_QUICK_SLOTS);
	SelectionRings.Reserve(UQuickSlotsInventorySystem::NUM_QUICK_SLOTS);
	CountTexts.Reserve(UQuickSlotsInventorySystem::NUM_QUICK_SLOTS);

	for (int32 Index = 0; Index < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++Index)
	{
		USizeBox* SlotBox = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			FName(*FString::Printf(TEXT("QuickSlot%d"), Index + 1)));
		SlotBox->SetWidthOverride(SlotSize);
		SlotBox->SetHeightOverride(SlotSize);

		// 48 px outer ring: sodium when selected, muted raised otherwise.
		UBorder* SelectionRing = WidgetTree->ConstructWidget<UBorder>(
			UBorder::StaticClass(),
			FName(*FString::Printf(TEXT("QuickSlotRing%d"), Index + 1)));
		SelectionRing->SetBrushColor(LamplighterUI::Raised() * 0.9f);
		SelectionRing->SetPadding(FMargin(RingWidth));

		UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(
			UBorder::StaticClass(),
			FName(*FString::Printf(TEXT("QuickSlotFrame%d"), Index + 1)));
		Frame->SetBrushColor(LamplighterUI::Surface() * 0.72f);
		Frame->SetPadding(FMargin(0.0f));

		UOverlay* Content = WidgetTree->ConstructWidget<UOverlay>(
			UOverlay::StaticClass(),
			FName(*FString::Printf(TEXT("QuickSlotContent%d"), Index + 1)));

		USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>(
			USizeBox::StaticClass(),
			FName(*FString::Printf(TEXT("QuickSlotIconBox%d"), Index + 1)));
		IconBox->SetWidthOverride(IconSize);
		IconBox->SetHeightOverride(IconSize);

		UImage* Icon = WidgetTree->ConstructWidget<UImage>(
			UImage::StaticClass(),
			FName(*FString::Printf(TEXT("ImageItem%d"), Index + 1)));
		Icon->SetVisibility(ESlateVisibility::Hidden);
		IconBox->SetContent(Icon);
		if (UOverlaySlot* IconSlot = Content->AddChildToOverlay(IconBox))
		{
			IconSlot->SetHorizontalAlignment(HAlign_Center);
			IconSlot->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* CountText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(),
			FName(*FString::Printf(TEXT("Count%d"), Index + 1)));
		CountText->SetFont(LamplighterUI::MonoFont(10));
		CountText->SetColorAndOpacity(FSlateColor(LamplighterUI::Bone()));
		CountText->SetShadowOffset(FVector2D(1.0f, 1.0f));
		CountText->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f));
		CountText->SetJustification(ETextJustify::Right);
		CountText->SetText(FText::GetEmpty());
		if (UOverlaySlot* CountSlot = Content->AddChildToOverlay(CountText))
		{
			CountSlot->SetHorizontalAlignment(HAlign_Right);
			CountSlot->SetVerticalAlignment(VAlign_Bottom);
			CountSlot->SetPadding(FMargin(0.0f, 0.0f, 4.0f, 2.0f));
		}

		Frame->SetContent(Content);
		SelectionRing->SetContent(Frame);
		SlotBox->SetContent(SelectionRing);
		if (UHorizontalBoxSlot* BarSlot = SlotBar->AddChildToHorizontalBox(SlotBox))
		{
			BarSlot->SetPadding(FMargin(
				0.0f, 0.0f, Index + 1 < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS ? SlotGap : 0.0f, 0.0f));
			BarSlot->SetVerticalAlignment(VAlign_Bottom);
		}

		ItemImages.Add(Icon);
		SelectionRings.Add(SelectionRing);
		CountTexts.Add(CountText);
	}

	UpdateSelection();
}

void UQuickSlotsWidget::SelectedSlotID(const int32 SlotIndex)
{
	SelectedID = FMath::Clamp(SlotIndex, 0, UQuickSlotsInventorySystem::NUM_QUICK_SLOTS - 1);
	UpdateSelection();
	RefreshFromInventory();
}

void UQuickSlotsWidget::RefreshFromInventory()
{
	if (ItemImages.Num() != UQuickSlotsInventorySystem::NUM_QUICK_SLOTS)
	{
		return;
	}

	const TArray<FQuickSlotData> Slots = UQuickSlotsInventorySystem::GetAllQuickSlots();
	const AGameplayPlayerController* PC =
		Cast<AGameplayPlayerController>(GetOwningPlayer());
	const bool bPanelOpen = PC && PC->IsAnyPanelOpen();

	// Idle guard: rebuilding nine brushes/texts at 6.7 Hz invalidated Slate every tick and showed
	// up as game-thread hitches in the 1440p soak. Recompute only when an item, the selection or
	// the panel state actually changes (the panel state controls the selected-name visibility).
	uint32 Signature = 0;
	for (const FQuickSlotData& Data : Slots)
	{
		Signature = HashCombine(Signature, GetTypeHash(Data.ItemID));
		Signature = HashCombine(Signature, GetTypeHash(Data.ItemCount));
	}
	if (bHasInventorySignature
		&& Signature == LastInventorySignature
		&& SelectedID == LastSignatureSelectedID
		&& bPanelOpen == bLastPanelOpen)
	{
		return;
	}
	LastInventorySignature = Signature;
	LastSignatureSelectedID = SelectedID;
	bLastPanelOpen = bPanelOpen;
	bHasInventorySignature = true;

	for (int32 Index = 0; Index < ItemImages.Num(); ++Index)
	{
		UImage* Icon = ItemImages[Index];
		UTextBlock* CountText = CountTexts.IsValidIndex(Index) ? CountTexts[Index] : nullptr;
		const FQuickSlotData Data = Slots.IsValidIndex(Index) ? Slots[Index] : FQuickSlotData();
		const bool bHasItem = Data.ItemCount > 0 && (Data.ItemID > 0 || Data.BlockID > 0);

		if (!Icon)
		{
			continue;
		}

		if (bHasItem)
		{
			UTexture2D* Texture = Data.ItemID > 0
				? FItemRegistry::Get().GetIcon(Data.ItemID)
				: nullptr;
			if (!Texture && Data.BlockID > 0)
			{
				Texture = AChunkActor::GetBlockIconTexture(Data.BlockID);
			}

			if (Texture)
			{
				Icon->SetBrushFromTexture(Texture, false);
				Icon->SetVisibility(ESlateVisibility::Visible);
			}
			else
			{
				Icon->SetVisibility(ESlateVisibility::Hidden);
			}
			if (CountText)
			{
				CountText->SetText(Data.ItemCount > 1
					? FText::AsNumber(Data.ItemCount)
					: FText::GetEmpty());
			}
		}
		else
		{
			Icon->SetVisibility(ESlateVisibility::Hidden);
			if (CountText)
			{
				CountText->SetText(FText::GetEmpty());
			}
		}
	}

	const FQuickSlotData Selected = Slots.IsValidIndex(SelectedID)
		? Slots[SelectedID]
		: FQuickSlotData();
	const FText Name = QuickSlotItemName(Selected);
	if (SelectedNameText)
	{
		SelectedNameText->SetText(Name);
		SelectedNameText->SetVisibility((Name.IsEmpty() || bPanelOpen)
			? ESlateVisibility::Collapsed
			: ESlateVisibility::HitTestInvisible);
	}

	UpdateSelection();
}

void UQuickSlotsWidget::UpdateSelection()
{
	for (int32 Index = 0; Index < SelectionRings.Num(); ++Index)
	{
		if (UBorder* Ring = SelectionRings[Index])
		{
			Ring->SetBrushColor(Index == SelectedID
				? LamplighterUI::Sodium()
				: LamplighterUI::Raised() * 0.9f);
		}
	}
}

void UQuickSlotsWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	BreathSeconds += InDeltaTime;
	BreathAccumulator += InDeltaTime;
	if (SlotBar && BreathAccumulator >= 0.05f)
	{
		// 20 Hz is smooth for a 4 s cycle and avoids a render-transform invalidation every frame.
		BreathAccumulator = 0.0f;
		const float Phase = FMath::Sin(BreathSeconds * (2.0f * PI / BreathPeriodSeconds));
		const float Scale = 1.0f + BreathAmplitude * (0.5f + 0.5f * Phase);
		SlotBar->SetRenderScale(FVector2D(Scale, Scale));
	}

	RefreshAccumulator += InDeltaTime;
	if (RefreshAccumulator >= RefreshSeconds)
	{
		RefreshAccumulator = 0.0f;
		RefreshFromInventory();
	}

	LegacyScanAccumulator += InDeltaTime;
	if (LegacyScanAccumulator >= 1.0f)
	{
		LegacyScanAccumulator = 0.0f;
		ScanLegacyHud();
	}
}

void UQuickSlotsWidget::ScanLegacyHud()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TObjectIterator<UUserWidget> It; It; ++It)
	{
		UUserWidget* Widget = *It;
		if (!Widget || Widget == this || Widget->GetWorld() != World)
		{
			continue;
		}

		const FString ClassName = Widget->GetClass()->GetName();

		// Keep the Blueprint HUD alive for whatever input graph it owns, but hide its pixels:
		// the native HUD owns the reticle, block tooltip, item name and hotbar now.
		if (ClassName.Contains(TEXT("WB_HUD")) || ClassName.Contains(TEXT("WB_QuickSlots")))
		{
			// Remove the legacy HUD from the viewport instead of only hiding it: an opacity-0
			// Blueprint still ticks (block trace, tooltip updates) and duplicated the native
			// HUD's work. The object stays alive for any external reference.
			if (Widget->IsInViewport())
			{
				Widget->RemoveFromParent();
			}
			if (!bLegacyHudHidden)
			{
				bLegacyHudHidden = true;
				UE_LOG(LogTemp, Log, TEXT("QuickSlotsWidget: legacy WB_HUD/WB_QuickSlots removed from viewport."));
			}
			continue;
		}

		// Legacy horror HUD: D10 removes the persistent health/stamina bar. This widget
		// contains only that bar (SafeZone > Border > ProgressBar), so collapse it whole.
		if (ClassName.Contains(TEXT("UI_Horror")))
		{
			if (Widget->IsVisible())
			{
				Widget->SetVisibility(ESlateVisibility::Collapsed);
			}
			if (!bHorrorHudHidden)
			{
				bHorrorHudHidden = true;
				UE_LOG(LogTemp, Log, TEXT("QuickSlotsWidget: legacy UI_Horror bar hidden."));
			}
		}
	}
}
