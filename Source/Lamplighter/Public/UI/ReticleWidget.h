// LAMPLIGHTER - native reticle and block tooltip (UI-01h).
//
// Replaces the last visible legacy WB_HUD elements: a 4 px dot with a 1 px dark outline at the
// centre, and a compact mono tooltip 8 px above it. The tooltip traces the same block the mining
// and placement code use and stays hidden while an interactive panel is open.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ReticleWidget.generated.h"

class AWorldGenerator;
class UBorder;
class UCanvasPanel;
class UImage;
class UTextBlock;
class UWidget;

UCLASS()
class LAMPLIGHTER_API UReticleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	explicit UReticleWidget(const FObjectInitializer& ObjectInitializer);

	/** Bench/diagnostic: current crosshair fade state. */
	float GetDotOpacityForTest() const { return DotOpacity; }
	float GetNoTargetSecondsForTest() const { return NoTargetSeconds; }
	bool HasTargetForTest() const { return bHasTarget; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildLayout();
	void RefreshTarget();
	void ApplyTarget(uint8 BlockID, float Durability);
	void HideTooltip();

	UPROPERTY()
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY()
	TObjectPtr<UWidget> DotWidget;

	UPROPERTY()
	TObjectPtr<UBorder> TooltipPanel;

	UPROPERTY()
	TObjectPtr<UImage> TooltipIcon;

	UPROPERTY()
	TObjectPtr<UTextBlock> TooltipName;

	UPROPERTY()
	TObjectPtr<UTextBlock> TooltipDurability;

	TWeakObjectPtr<AWorldGenerator> CachedGenerator;
	float TraceAccumulator = 0.0f;
	float HoverSeconds = 0.0f;
	float TooltipOpacity = 0.0f;
	float LastAppliedOpacity = -1.0f;
	float NoTargetSeconds = 0.0f;
	float DotOpacity = 1.0f;
	float LastAppliedDotOpacity = -1.0f;
	float CurrentDurability = -1.0f;
	uint8 CurrentBlockID = 0;
	bool bHasTarget = false;
};
