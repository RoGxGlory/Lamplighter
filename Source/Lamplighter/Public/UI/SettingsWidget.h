// LAMPLIGHTER — settings screen, built entirely in C++.
// See design/ui/ui-direction.md §3.4 and §7.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/VerticalBox.h"
#include "InputCoreTypes.h"
#include "Input/LamplighterInputBindings.h"
#include "UI/GameSettingsSubsystem.h"
#include "SettingsWidget.generated.h"

class UBorder;
class UButton;
class UComboBoxString;
class USlider;
class UTextBlock;

/**
 * Click proxy for one rebindable action. UMG dynamic delegates cannot carry an enum
 * argument, so each key chip owns a tiny object that forwards its action.
 */
UCLASS()
class LAMPLIGHTER_API URebindKeyProxy : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<class USettingsWidget> Owner;

	ELamplighterInputAction Action = ELamplighterInputAction::QuickSlot1;

	UFUNCTION()
	void HandleClicked();
};

UCLASS()
class LAMPLIGHTER_API USettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	USettingsWidget(const FObjectInitializer& ObjectInitializer);

	/** Raised when the player asks to go back. */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBackRequested);
	UPROPERTY(BlueprintAssignable, Category = "Settings")
	FOnBackRequested OnBackRequested;

	/** Put one action's key chip into "press a key" mode. */
	void BeginRebind(ELamplighterInputAction Action);

	/** Bench/debug: open the Contrôles tab; `ActionIndex >= 0` starts that action's capture. */
	void DebugShowControlsPage(int32 ActionIndex = INDEX_NONE);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(
		const FGeometry& InGeometry,
		const FPointerEvent& InMouseEvent) override;

private:
	void BuildLayout();
	void ShowPage(int32 PageIndex);
	void RefreshValues();

	// --- page builders ---
	void BuildGraphicsPage(UVerticalBox* Container);
	void BuildGameplayPage(UVerticalBox* Container);
	void BuildAccessibilityPage(UVerticalBox* Container);
	void BuildControlsPage(UVerticalBox* Container);

	/** One "action label + key chip" row on the controls page. */
	UButton* MakeRebindRow(UVerticalBox* Column, ELamplighterInputAction Action);
	void RefreshBindingLabels();
	void CancelRebind();

	/** Finish a capture with a key or mouse button and refresh the chips. */
	void CompleteRebind(const FKey& Key);

	// --- field helpers ---
	class USlider* MakeSlider(UVerticalBox* Container, const FText& Label, float Min, float Max, float Value);
	class UCheckBox* MakeToggle(UVerticalBox* Container, const FText& Label, bool Value);
	class UComboBoxString* MakeDropdown(UVerticalBox* Container, const FText& Label, const TArray<FString>& Options, int32 Selected);

	// --- slider handlers ---
	UFUNCTION() void OnRenderDistanceChanged(float V);
	UFUNCTION() void OnWindStrengthChanged(float V);
	UFUNCTION() void OnFOVChanged(float V);
	UFUNCTION() void OnMouseSensitivityChanged(float V);
	UFUNCTION() void OnSubtitleSizeChanged(float V);
	UFUNCTION() void OnCameraShakeChanged(float V);
	UFUNCTION() void OnUITextScaleChanged(float V);

	// --- toggle handlers ---
	UFUNCTION() void OnFastLeavesChanged(bool V);
	UFUNCTION() void OnLeafParticlesChanged(bool V);
	UFUNCTION() void OnMotionBlurChanged(bool V);
	UFUNCTION() void OnSubtitlesChanged(bool V);
	UFUNCTION() void OnPauseInventoryChanged(bool V);
	UFUNCTION() void OnBulbFlickerChanged(bool V);
	UFUNCTION() void OnHUDBreathingChanged(bool V);

	// --- dropdown handlers ---
	UFUNCTION() void OnColourblindChanged(FString Item, ESelectInfo::Type Type);
	UFUNCTION() void OnGraphicsPresetChanged(FString Item, ESelectInfo::Type Type);
	UFUNCTION() void OnUpscalerChanged(FString Item, ESelectInfo::Type Type);

	// --- controls handlers ---
	UFUNCTION() void HandleResetBindingsClicked();
	UFUNCTION() void HandleBindingChanged(ELamplighterInputAction Action, FKey NewKey);

	// --- graphics preset handlers ---
	UFUNCTION() void OnResolutionScaleChanged(float V);
	UFUNCTION() void OnFrameGenerationChanged(bool V);

	/** Refresh the note under the upscaler dropdown. */
	void UpdateUpscalerNote(int32 UpscalerId);

	UButton* MakeTabButton(const FText& Label, int32 PageIndex);

	// --- tab handlers ---
	UFUNCTION() void HandleGraphicsTab();
	UFUNCTION() void HandleGameplayTab();
	UFUNCTION() void HandleAccessibilityTab();
	UFUNCTION() void HandleControlsTab();
	UFUNCTION() void HandleBackClicked();

	UGameSettingsSubsystem* GetSettings() const;

	UPROPERTY() TArray<TObjectPtr<UButton>> TabButtons;
	UPROPERTY() TArray<TObjectPtr<UVerticalBox>> Pages;
	UPROPERTY() TObjectPtr<UBorder> Panel;
	UPROPERTY() TObjectPtr<UComboBoxString> GraphicsPresetCombo;
	UPROPERTY() TObjectPtr<USlider> ResolutionScaleSlider;
	UPROPERTY() TObjectPtr<UComboBoxString> UpscalerCombo;
	UPROPERTY() TObjectPtr<UTextBlock> UpscalerNoteText;
	UPROPERTY() TObjectPtr<UCheckBox> FrameGenerationToggle;
	UPROPERTY() int32 CurrentPage = 0;

	/** Maps the visible upscaler dropdown entries to 0 = TSR, 1 = DLSS, 2 = FSR. */
	TArray<int32> UpscalerIds;

	/** One proxy per rebindable action, kept alive for the dynamic click delegate. */
	UPROPERTY() TArray<TObjectPtr<URebindKeyProxy>> RebindProxies;

	/** Key chip text per action; refreshed from the binding subsystem. */
	UPROPERTY() TMap<ELamplighterInputAction, TObjectPtr<UTextBlock>> RebindKeyLabels;

	/** Hint line above the chips; also used for rejected-key feedback. */
	UPROPERTY() TObjectPtr<UTextBlock> ControlsHintText;

	ELamplighterInputAction PendingRebindAction = ELamplighterInputAction::QuickSlot1;

	/** True between a key-chip click and the next key press (or Escape). */
	bool bListeningForRebind = false;

	/** Guards programmatic combo/slider writes from re-entering the change handlers. */
	bool bUpdatingGraphicsControls = false;
};
