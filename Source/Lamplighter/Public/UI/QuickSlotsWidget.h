// LAMPLIGHTER - native quick-slot HUD (UI-01g).
//
// Replaces the legacy WB_QuickSlots visuals with the Lamplighter hotbar: nine 48 px slots,
// 2 px gaps, 24 px from the bottom edge, a 2 px sodium selection ring, no glow, and the
// selected item name above the bar. The legacy Blueprint widget stays alive (render opacity 0)
// so its input/selection graph keeps working; number keys are also bound natively by the
// player controller and routed through the same SelectedSlotID event.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "QuickSlotsWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UHorizontalBox;
class UImage;
class UTextBlock;

UCLASS()
class LAMPLIGHTER_API UQuickSlotsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	explicit UQuickSlotsWidget(const FObjectInitializer& ObjectInitializer);

	/** 0-based selected slot. Mirrors the legacy WB_QuickSlots property for reflection users. */
	UPROPERTY(BlueprintReadWrite, Category = "Quick Slots")
	int32 SelectedID = 0;

	/**
	 * Legacy-compatible selection event: the inventory system calls a UFUNCTION named
	 * `SelectedSlotID` with the 0-based index, exactly as it does on WB_QuickSlots.
	 */
	UFUNCTION()
	void SelectedSlotID(int32 SlotIndex);

	/** Rebuild icons, counts and the selected name from UQuickSlotsInventorySystem. */
	UFUNCTION(BlueprintCallable, Category = "Quick Slots")
	void RefreshFromInventory();

	/** Nine icon images; `RefreshQuickSlotVisual` finds this array by name. */
	UPROPERTY()
	TArray<TObjectPtr<UImage>> ItemImages;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildLayout();
	void UpdateSelection();
	void ScanLegacyHud();

	UPROPERTY()
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY()
	TObjectPtr<UHorizontalBox> SlotBar;

	UPROPERTY()
	TObjectPtr<UTextBlock> SelectedNameText;

	/** Outer 2 px frame of each slot; sodium when selected, muted raised otherwise. */
	UPROPERTY()
	TArray<TObjectPtr<UBorder>> SelectionRings;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> CountTexts;

	float RefreshAccumulator = 0.0f;
	float BreathSeconds = 0.0f;
	float BreathAccumulator = 0.0f;
	float LegacyScanAccumulator = 0.0f;
	uint32 LastInventorySignature = 0;
	int32 LastSignatureSelectedID = -1;
	bool bHasInventorySignature = false;
	bool bLastPanelOpen = false;
	bool bLegacyHudHidden = false;
	bool bHorrorHudHidden = false;
};
