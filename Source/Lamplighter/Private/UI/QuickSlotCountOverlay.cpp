#include "UI/QuickSlotCountOverlay.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "QuickSlotsInventorySystem.h"
#include "UI/LamplighterUIStyle.h"

UQuickSlotCountOverlay::UQuickSlotCountOverlay(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> UQuickSlotCountOverlay::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UQuickSlotCountOverlay::BuildLayout()
{
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("QuickSlotCountCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	CountTexts.Reserve(UQuickSlotsInventorySystem::NUM_QUICK_SLOTS);
	for (int32 SlotIndex = 0; SlotIndex < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++SlotIndex)
	{
		UTextBlock* CountText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(),
			FName(*FString::Printf(TEXT("SlotCount%d"), SlotIndex + 1)));
		CountText->SetFont(LamplighterUI::MonoFont(11));
		CountText->SetColorAndOpacity(FSlateColor(LamplighterUI::Bone()));
		CountText->SetShadowOffset(FVector2D(1.f, 1.f));
		CountText->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
		CountText->SetJustification(ETextJustify::Right);
		CountText->SetVisibility(ESlateVisibility::Collapsed);

		if (UCanvasPanelSlot* TextSlot = RootCanvas->AddChildToCanvas(CountText))
		{
			TextSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
			TextSlot->SetAlignment(FVector2D(1.f, 1.f));
			TextSlot->SetAutoSize(true);
			TextSlot->SetZOrder(10);
		}
		CountTexts.Add(CountText);
	}
}

void UQuickSlotCountOverlay::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!IsVisible())
	{
		return;
	}

	RefreshAccumulator += InDeltaTime;
	if (RefreshAccumulator < 0.2f)
	{
		return;
	}
	RefreshAccumulator = 0.0f;
	RefreshCounts(MyGeometry);
}

bool UQuickSlotCountOverlay::HudHasCountWidget(const int32 SlotIndex) const
{
	UUserWidget* Hud = CachedHud.Get();
	if (!Hud)
	{
		return false;
	}

	const FName Names[] = {
		FName(*FString::Printf(TEXT("ItemCount%d"), SlotIndex + 1)),
		FName(*FString::Printf(TEXT("ItemCount_%d"), SlotIndex + 1)),
		FName(*FString::Printf(TEXT("Count%d"), SlotIndex + 1)),
		FName(*FString::Printf(TEXT("Count_%d"), SlotIndex + 1)),
		FName(*FString::Printf(TEXT("TextCount%d"), SlotIndex + 1)),
		FName(*FString::Printf(TEXT("Quantity%d"), SlotIndex + 1)),
		FName(*FString::Printf(TEXT("Amount%d"), SlotIndex + 1)),
	};
	for (const FName& Name : Names)
	{
		if (Hud->GetWidgetFromName(Name))
		{
			return true;
		}
	}
	return false;
}

void UQuickSlotCountOverlay::RefreshCounts(const FGeometry& MyGeometry)
{
	UUserWidget* Hud = UQuickSlotsInventorySystem::ResolveQuickSlotsWidget(GetOwningPlayerPawn());
	if (!Hud)
	{
		CachedHud.Reset();
		for (UTextBlock* Text : CountTexts)
		{
			if (Text)
			{
				Text->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		return;
	}
	CachedHud = Hud;

	const FVector2D LocalSize = MyGeometry.GetLocalSize();
	const FVector2D AbsoluteSize = MyGeometry.GetAbsoluteSize();
	if (LocalSize.X <= 0.f || LocalSize.Y <= 0.f || AbsoluteSize.X <= 0.f || AbsoluteSize.Y <= 0.f)
	{
		return;
	}
	const FVector2D Scale(LocalSize.X / AbsoluteSize.X, LocalSize.Y / AbsoluteSize.Y);
	const FVector2D OverlayOrigin = MyGeometry.GetAbsolutePosition();

	for (int32 SlotIndex = 0; SlotIndex < CountTexts.Num(); ++SlotIndex)
	{
		UTextBlock* CountText = CountTexts[SlotIndex];
		if (!CountText)
		{
			continue;
		}

		const int32 Count = UQuickSlotsInventorySystem::GetQuickSlotItemCount(SlotIndex);
		if (Count <= 1 || HudHasCountWidget(SlotIndex))
		{
			CountText->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		UWidget* IconWidget = nullptr;
		const FName IconNames[] = {
			FName(*FString::Printf(TEXT("ImageItem%d"), SlotIndex + 1)),
			FName(*FString::Printf(TEXT("Image Item %d"), SlotIndex + 1)),
			FName(*FString::Printf(TEXT("Image_Item_%d"), SlotIndex + 1)),
			FName(*FString::Printf(TEXT("ItemImage%d"), SlotIndex + 1)),
			FName(*FString::Printf(TEXT("Slot%d"), SlotIndex + 1)),
		};
		for (const FName& Name : IconNames)
		{
			IconWidget = Hud->GetWidgetFromName(Name);
			if (IconWidget)
			{
				break;
			}
		}

		if (!IconWidget || !IconWidget->IsVisible())
		{
			CountText->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const FGeometry& IconGeometry = IconWidget->GetCachedGeometry();
		const FVector2D IconAbsoluteSize = IconGeometry.GetAbsoluteSize();
		if (IconAbsoluteSize.X <= 0.f || IconAbsoluteSize.Y <= 0.f)
		{
			CountText->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const FVector2D IconLocal = (IconGeometry.GetAbsolutePosition() - OverlayOrigin) * Scale;
		const FVector2D IconSize(IconAbsoluteSize.X * Scale.X, IconAbsoluteSize.Y * Scale.Y);
		const FVector2D BottomRight = IconLocal + IconSize - FVector2D(4.f, 2.f);

		if (UCanvasPanelSlot* TextSlot = Cast<UCanvasPanelSlot>(CountText->Slot))
		{
			TextSlot->SetPosition(BottomRight);
			TextSlot->SetAutoSize(true);
			TextSlot->SetAlignment(FVector2D(1.f, 1.f));
		}

		CountText->SetText(FText::FromString(FString::Printf(TEXT("×%d"), Count)));
		CountText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}
