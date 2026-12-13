// LAMPLIGHTER - native item-furnace panel (ITEM-02).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "FurnaceWidget.generated.h"

class AWorldGenerator;
class UButton;
class UProgressBar;
class UTextBlock;
class UVerticalBox;

/**
 * Native panel for the item-mode furnace. Shows the input, fuel and output item stacks plus the
 * cook progress, and lets the player collect the output. It reads the furnace state; it owns no
 * gameplay state and sends intent through AWorldGenerator::ServiceFurnaceFromInventory.
 */
UCLASS()
class LAMPLIGHTER_API UFurnaceWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Show/refresh the panel for the given generator and placed furnace voxel. */
	void ShowFurnace(AWorldGenerator* Generator, const FIntVector& Voxel);

	void HideFurnace();

	bool IsFurnaceVisible() const { return IsVisible(); }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UFUNCTION()
	void HandleCollect();

	UFUNCTION()
	void HandleClose();

private:
	void BuildLayout();
	void RefreshFromFurnace();

	UPROPERTY()
	TObjectPtr<UTextBlock> InputText;

	UPROPERTY()
	TObjectPtr<UTextBlock> FuelText;

	UPROPERTY()
	TObjectPtr<UTextBlock> OutputText;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY()
	TObjectPtr<UProgressBar> CookBar;

	UPROPERTY()
	TObjectPtr<UButton> CollectButton;

	UPROPERTY()
	TObjectPtr<UButton> CloseButton;

	TWeakObjectPtr<AWorldGenerator> FurnaceGenerator;
	FIntVector FurnaceVoxel = FIntVector::ZeroValue;
	float RefreshAccumulator = 0.0f;
};
