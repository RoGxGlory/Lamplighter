// LAMPLIGHTER - native stack-count overlay for the legacy quick-slot HUD (UI-01).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "QuickSlotCountOverlay.generated.h"

class UCanvasPanel;
class UTextBlock;
class UUserWidget;

/**
 * Draws the stack count of each quick slot over the legacy `WB_QuickSlots` widget.
 *
 * The Blueprint asset only ships `ImageItem1..9` (no text widget), so the native panels and this
 * overlay are the only way to show counts without editing the asset. Positions are sampled from
 * the live image geometry every 0.2 s, which keeps the labels aligned through DPI/viewport
 * changes. The overlay is hit-test invisible and skips slots whose HUD already provides a count
 * text widget (future UI-01 restyle).
 */
UCLASS()
class LAMPLIGHTER_API UQuickSlotCountOverlay : public UUserWidget
{
	GENERATED_BODY()

public:
	UQuickSlotCountOverlay(const FObjectInitializer& ObjectInitializer);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildLayout();
	void RefreshCounts(const FGeometry& MyGeometry);
	bool HudHasCountWidget(int32 SlotIndex) const;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> CountTexts;

	TWeakObjectPtr<UUserWidget> CachedHud;
	float RefreshAccumulator = 0.0f;
};
