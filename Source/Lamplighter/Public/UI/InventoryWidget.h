// LAMPLIGHTER - inventory screen: 9 live quick slots, vitals summary and the Angel threat rim.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "QuickSlotsInventorySystem.h"
#include "InventoryWidget.generated.h"

class AWorldGenerator;
class UBorder;
class UCanvasPanel;
class UImage;
class UInventoryWidget;
class UTextBlock;

/**
 * One interactive quick-slot cell in the inventory screen. Click/drag/right-click are forwarded
 * to the owning UInventoryWidget; the widget only draws the current stack.
 */
UCLASS()
class LAMPLIGHTER_API UInventorySlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(UInventoryWidget* InOwner, int32 InSlotIndex);
	void SetStack(const FQuickSlotData& SlotData, bool bSelected);

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void NativeOnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& MouseEvent) override;

	int32 GetSlotIndex() const { return SlotIndex; }

private:
	void ApplyBackground(bool bHovered);

	UPROPERTY()
	TObjectPtr<UBorder> Frame;

	UPROPERTY()
	TObjectPtr<UImage> Icon;

	UPROPERTY()
	TObjectPtr<UTextBlock> CountText;

	TWeakObjectPtr<UInventoryWidget> Owner;
	int32 SlotIndex = 0;
	bool bSelected = false;
	bool bPressed = false;
	bool bDragging = false;
	FVector2D PressScreenPosition = FVector2D::ZeroVector;
};

/**
 * Real-time inventory panel (Tab).
 *
 * The world is not paused. The panel is a live view of UQuickSlotsInventorySystem and
 * UPlayerVitalSystem; it never owns items or vitals. Slots support drag-to-swap/merge and
 * right-click half-stack splitting. When an Angel is within 15 blocks, a 6 px warm rim pulses at
 * 0.8 Hz (design/ui/ui-direction.md §3.5).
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

	// -- slot interaction, called by UInventorySlotWidget ---------------------
	void HandleSlotClicked(int32 SlotIndex);
	void HandleSlotRightClicked(int32 SlotIndex, const FVector2D& ScreenPosition);
	void BeginSlotDrag(int32 SlotIndex);
	void UpdateSlotDrag(const FVector2D& ScreenPosition);
	void EndSlotDrag(const FVector2D& ScreenPosition);

	/** Return the half-stack held on the cursor to the quick slots (called on close). */
	void ReturnHeldStack();

	bool HasHeldItems() const { return HeldItemCount > 0; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildLayout();
	void BuildDragGhost();
	void UpdateHeldGhost(const FVector2D& ScreenPosition);
	void EnsureGhostFromHeld();
	int32 PlaceHeldItems(int32 SlotIndex, int32 MaxCount);
	void SpawnHeldOverflow(int32 ItemID, int32 Count);
	void UpdateThreat(float DeltaTime);
	void RefreshVitals();
	AWorldGenerator* ResolveWorldGenerator();
	UInventorySlotWidget* FindSlotUnder(const FVector2D& ScreenPosition) const;

	UPROPERTY() TObjectPtr<UBorder> Panel;
	UPROPERTY() TObjectPtr<UBorder> ThreatBorder;
	UPROPERTY() TObjectPtr<UTextBlock> SelectedName;
	UPROPERTY() TObjectPtr<UTextBlock> HealthText;
	UPROPERTY() TObjectPtr<UTextBlock> StaminaText;
	UPROPERTY() TObjectPtr<UTextBlock> ArmorText;
	UPROPERTY() TObjectPtr<UTextBlock> LevelText;
	UPROPERTY() TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY() TArray<TObjectPtr<UInventorySlotWidget>> SlotWidgets;

	UPROPERTY() TObjectPtr<UBorder> DragGhost;
	UPROPERTY() TObjectPtr<UImage> DragGhostIcon;
	UPROPERTY() TObjectPtr<UTextBlock> DragGhostCount;

	TWeakObjectPtr<AWorldGenerator> CachedWorldGenerator;
	float RefreshAccumulator = 0.0f;
	float ThreatUpdateAccumulator = 0.0f;
	float CurrentThreatAlpha = 0.0f;
	float LastAppliedThreatAlpha = -1.0f;
	bool bThreatActive = false;
	int32 DragSourceSlot = INDEX_NONE;
	int32 HeldItemID = 0;
	int32 HeldItemCount = 0;
};
