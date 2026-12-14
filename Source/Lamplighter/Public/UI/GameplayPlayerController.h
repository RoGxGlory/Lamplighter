// LAMPLIGHTER — gameplay player controller: owns the pause widget and input.

#pragma once

#include "CoreMinimal.h"
#include "Combat/DamageTypes.h"
#include "GameFramework/PlayerController.h"
#include "UI/InventoryWidget.h"
#include "UI/PauseWidget.h"
#include "UI/SettingsWidget.h"
#include "GameplayPlayerController.generated.h"

class UCombatCueSubsystem;
class UCombatFeedbackWidget;
class UFurnaceWidget;
class UContainerWidget;
class UCraftingWidget;
class UQuickSlotsWidget;
class UReticleWidget;
class USubtitleWidget;
class UDeathPipelineSubsystem;
class UPlayerVitalSystem;
struct FInputActionValue;
struct FInputKeyEventArgs;

UCLASS()
class LAMPLIGHTER_API AGameplayPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGameplayPlayerController();

	/**
	 * Whether the C++ `HandlePlacePressed` runs the full placement pipeline.
	 *
	 * On by default now that the legacy HUD/placement Blueprint graph is retired: right mouse
	 * button triggers the C++ trace/place/consume path. Set false only to A/B the old graph.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement")
	bool bCppOwnsPlacement = true;

	/** Trace the view and damage the first mob in reach. Returns true when a mob was hit. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool TryMeleeAttack();

public:
	/** World death pipeline, for kill counters and quest/UI observers. */
	UFUNCTION(BlueprintPure, Category = "Combat|Death")
	UDeathPipelineSubsystem* GetDeathPipeline() const;

	/** Last camera-shake scale applied, after the user's setting (diagnostics/tests). */
	UFUNCTION(BlueprintPure, Category = "Combat|Feedback")
	float GetLastCameraShakeScale() const { return LastCameraShakeScale; }

	/** World cue executor for diagnostics/tests. */
	UFUNCTION(BlueprintPure, Category = "Combat|Feedback")
	UCombatCueSubsystem* GetCombatCues() const;

	/** Combat overlay for diagnostics/PIE (not a gameplay dependency). */
	UFUNCTION(BlueprintPure, Category = "Combat|Feedback")
	UCombatFeedbackWidget* GetCombatFeedbackWidget() const { return CombatFeedbackWidget; }

	/** Inventory panel for diagnostics/PIE. */
	UFUNCTION(BlueprintPure, Category = "UI")
	UInventoryWidget* GetInventoryWidget() const { return InventoryWidget; }

	/** Item furnace panel. */
	UFUNCTION(BlueprintPure, Category = "UI")
	UFurnaceWidget* GetFurnaceWidget() const { return FurnaceWidget; }

	/** POI container panel. */
	UFUNCTION(BlueprintPure, Category = "UI")
	UContainerWidget* GetContainerWidget() const { return ContainerWidget; }

	/** Crafting table panel. */
	UFUNCTION(BlueprintPure, Category = "UI")
	UCraftingWidget* GetCraftingWidget() const { return CraftingWidget; }

	/** Debug/bench hook: run the C++ placement pipeline without an input event. */
	void DebugPlaceBlock() { HandlePlacePressed(); }

	/** Console/debug: toggle the native inventory panel (screenshots/tests). */
	UFUNCTION(Exec)
	void ToggleInventory();

	/** Bench/debug: show the pause panel without pausing the world (screenshots). */
	UFUNCTION(Exec)
	void DebugPauseMenu();

	/** Bench/debug: show the settings panel without pausing the world (screenshots). */
	UFUNCTION(Exec)
	void DebugSettingsPanel();

	/** Bench/debug: show Settings > Contrôles. `ActionIndex >= 0` starts a key capture. */
	void DebugSettingsControls(int32 ActionIndex = INDEX_NONE);

	/** Bench/debug: inject one simulated key press through the raw-key path. */
	void DebugPressKey(const FKey& Key);

	/** Bench/debug: inject the matching release for a simulated key. */
	void DebugReleaseKey(const FKey& Key);

	/** True while the inventory panel is open. */
	UFUNCTION(BlueprintPure, Category = "UI")
	bool IsInventoryOpen() const { return bInventoryOpen; }

	/** Native quick-slot HUD created by this controller; null before BeginPlay. */
	UQuickSlotsWidget* GetQuickSlotsWidget() const { return QuickSlotsWidget; }

	/** Native reticle widget created by this controller; null before BeginPlay. */
	UReticleWidget* GetReticleWidget() const { return ReticleWidget; }

	/** True while an interactive panel (inventory, crafting, furnace, container, pause) is open. */
	bool IsAnyPanelOpen() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual void OnPossess(APawn* InPawn) override;

	/** Bind the combat overlay to the current pawn's vitals. */
	void BindCombatFeedback();

	UFUNCTION()
	void HandlePlayerDamaged(EDamageType DamageType, float Amount);

	UFUNCTION()
	void HandlePausePressed();

	UFUNCTION()
	void HandleInventoryPressed();

	UFUNCTION()
	void HandleInventoryClosed();

	UFUNCTION()
	void HandlePlacePressed();

	/** Number keys 1-9 select the matching quick slot on the native HUD. */
	void SelectQuickSlotByIndex(int32 SlotIndex);

	/** Execute the configured hotkey, if it belongs to a rebindable action. */
	bool TryExecuteBoundAction(const FKey& Key);

	/** Close inventory/crafting/furnace/container panels. Returns true if one was open. */
	bool CloseGameplayPanels();

	/** Mouse wheel (IA_SwitchItem) cycles the native quick-slot selection. */
	void HandleSwitchItem(const FInputActionValue& Value);

	void HandleQuickSlot1();
	void HandleQuickSlot2();
	void HandleQuickSlot3();
	void HandleQuickSlot4();
	void HandleQuickSlot5();
	void HandleQuickSlot6();
	void HandleQuickSlot7();
	void HandleQuickSlot8();
	void HandleQuickSlot9();

	void ShowInventory();
	void HideInventory();

	UFUNCTION()
	void HandlePauseWidgetResume();

	UFUNCTION()
	void HandlePauseWidgetSettings();

	UFUNCTION()
	void HandlePauseWidgetQuit();

	void ShowPauseMenu();
	void HidePauseMenu();

	UPROPERTY()
	TObjectPtr<UPauseWidget> PauseWidget;

	UPROPERTY()
	TObjectPtr<USettingsWidget> SettingsWidget;

	UPROPERTY()
	TObjectPtr<UInventoryWidget> InventoryWidget;

	UPROPERTY()
	TObjectPtr<UCombatFeedbackWidget> CombatFeedbackWidget;

	UPROPERTY()
	TObjectPtr<UFurnaceWidget> FurnaceWidget;

	UPROPERTY()
	TObjectPtr<UContainerWidget> ContainerWidget;

	UPROPERTY()
	TObjectPtr<UCraftingWidget> CraftingWidget;

	UPROPERTY()
	TObjectPtr<UQuickSlotsWidget> QuickSlotsWidget;

	UPROPERTY()
	TObjectPtr<UReticleWidget> ReticleWidget;

	UPROPERTY()
	TObjectPtr<USubtitleWidget> SubtitleWidget;

	/** Retry binding until the possessed pawn exposes UPlayerVitalSystem. */
	FTimerHandle CombatBindTimerHandle;
	bool bCombatFeedbackBound = false;

	/** Vitals currently bound to the controller's camera feedback. */
	TWeakObjectPtr<UPlayerVitalSystem> BoundVitals;

	float LastCameraShakeScale = 0.0f;

	/** Cooldown for the axis-based mouse-wheel quick-slot switch. */
	float LastSwitchItemTime = -1.0f;

	bool bInventoryOpen = false;

	bool bIsPaused = false;
};
