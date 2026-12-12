// LAMPLIGHTER - inventory screen: 9 live quick slots, vitals summary and the Angel threat rim.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InventoryWidget.generated.h"

class AWorldGenerator;
class UBorder;
class UImage;
class UTextBlock;

/**
 * Real-time inventory panel (Tab).
 *
 * The world is not paused. The panel is a read-only view of UQuickSlotsInventorySystem and
 * UPlayerVitalSystem; it never owns items or vitals. When an Angel is within 15 blocks, a 6 px
 * warm rim pulses at 0.8 Hz (design/ui/ui-direction.md §3.5).
 */
UCLASS()
class LAMPLIGHTER_API UInventoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UInventoryWidget(const FObjectInitializer& ObjectInitializer);

	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnClosed);
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnClosed OnClosed;

	/** Re-read quick slots and vitals. Called on open and periodically while visible. */
	void RefreshFromInventory();

	/** True when an Angel is within the threat range. */
	UFUNCTION(BlueprintPure, Category = "Inventory|Threat")
	bool IsThreatActive() const { return bThreatActive; }

	/** Current 6 px rim alpha [0, 0.20] (diagnostics/tests). */
	UFUNCTION(BlueprintPure, Category = "Inventory|Threat")
	float GetThreatAlpha() const { return CurrentThreatAlpha; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildLayout();
	void UpdateThreat(float DeltaTime);
	void RefreshVitals();
	AWorldGenerator* ResolveWorldGenerator();

	UPROPERTY() TObjectPtr<UBorder> Panel;
	UPROPERTY() TObjectPtr<UBorder> ThreatBorder;
	UPROPERTY() TObjectPtr<UTextBlock> SelectedName;
	UPROPERTY() TObjectPtr<UTextBlock> HealthText;
	UPROPERTY() TObjectPtr<UTextBlock> StaminaText;
	UPROPERTY() TObjectPtr<UTextBlock> ArmorText;
	UPROPERTY() TObjectPtr<UTextBlock> LevelText;

	UPROPERTY() TArray<TObjectPtr<UBorder>> SlotBorders;
	UPROPERTY() TArray<TObjectPtr<UImage>> SlotIcons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> SlotCounts;

	TWeakObjectPtr<AWorldGenerator> CachedWorldGenerator;
	float RefreshAccumulator = 0.0f;
	float ThreatUpdateAccumulator = 0.0f;
	float CurrentThreatAlpha = 0.0f;
	float LastAppliedThreatAlpha = -1.0f;
	bool bThreatActive = false;
};
