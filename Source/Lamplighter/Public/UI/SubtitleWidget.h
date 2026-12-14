// LAMPLIGHTER - native subtitle presentation (UI-01i).
//
// Listens to USubtitleSubsystem and renders one cue at a time. Presentation only: no gameplay
// state, and the widget hides itself when subtitles are disabled in settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/SubtitleSubsystem.h"
#include "SubtitleWidget.generated.h"

class UBorder;
class UCanvasPanel;
class UTextBlock;
class UWidget;
class UVerticalBox;

UCLASS()
class LAMPLIGHTER_API USubtitleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	explicit USubtitleWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildLayout();
	void ApplyCue(const FLamplighterSubtitleCue& Cue);
	void HideNow();

	UFUNCTION()
	void HandleSubtitleShown(const FLamplighterSubtitleCue& Cue);

	UPROPERTY()
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY()
	TObjectPtr<UWidget> RootBox;

	UPROPERTY()
	TObjectPtr<UBorder> Panel;

	UPROPERTY()
	TObjectPtr<UTextBlock> SpeakerText;

	UPROPERTY()
	TObjectPtr<UTextBlock> LineText;

	float HoldRemaining = 0.0f;
	float Opacity = 0.0f;
	float LastAppliedOpacity = -1.0f;
	FLamplighterSubtitleCue PendingCue;
	bool bHasCue = false;
};

