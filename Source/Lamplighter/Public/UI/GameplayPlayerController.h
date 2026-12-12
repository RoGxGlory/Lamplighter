// LAMPLIGHTER — gameplay player controller: owns the pause widget and input.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UI/InventoryWidget.h"
#include "UI/PauseWidget.h"
#include "UI/SettingsWidget.h"
#include "GameplayPlayerController.generated.h"

class UCombatFeedbackWidget;
class UDeathPipelineSubsystem;

UCLASS()
class LAMPLIGHTER_API AGameplayPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGameplayPlayerController();

	/**
	 * Whether the C++ `HandlePlacePressed` runs the full placement pipeline.
	 *
	 * Off by default: a Blueprint binds IA_PlaceBlock and owns the placement graph. Leaving
	 * this false is what prevents a double commit when both the C++ binding and a Blueprint
	 * binding react to the same key. Turn it on only to test the C++ path alone.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement")
	bool bCppOwnsPlacement = false;

	/** Trace the view and damage the first mob in reach. Returns true when a mob was hit. */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool TryMeleeAttack();

public:
	/** World death pipeline, for kill counters and quest/UI observers. */
	UFUNCTION(BlueprintPure, Category = "Combat|Death")
	UDeathPipelineSubsystem* GetDeathPipeline() const;

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;

	/** Bind the combat overlay to the current pawn's vitals. */
	void BindCombatFeedback();

	UFUNCTION()
	void HandlePausePressed();

	UFUNCTION()
	void HandleInventoryPressed();

	UFUNCTION()
	void HandlePlacePressed();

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

	/** Retry binding until the possessed pawn exposes UPlayerVitalSystem. */
	FTimerHandle CombatBindTimerHandle;
	bool bCombatFeedbackBound = false;

	bool bInventoryOpen = false;

	bool bIsPaused = false;
};
