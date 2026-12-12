// LAMPLIGHTER - native POI container panel (ITEM-02d).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "World/POITypes.h"
#include "ContainerWidget.generated.h"

class AWorldGenerator;
class UButton;
class UTextBlock;
class UVerticalBox;

/**
 * Native panel for an authored POI container. Shows the authored stacks (icon/name/count) and
 * offers Take All / Close. It reads the container contents and sends the loot intent through
 * AWorldGenerator::LootPOIContainerAtVoxel; it owns no gameplay state.
 */
UCLASS()
class LAMPLIGHTER_API UContainerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void ShowContainer(
		AWorldGenerator* Generator,
		const FIntVector& Voxel,
		FName InContainerId,
		const TArray<FPOIItemStack>& InStacks);

	void HideContainer();

	bool IsContainerVisible() const { return IsVisible(); }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	UFUNCTION()
	void HandleTakeAll();

	UFUNCTION()
	void HandleClose();

private:
	void BuildLayout();
	void RefreshRows();
	FText GetContainerTitle() const;

	UPROPERTY()
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY()
	TObjectPtr<UTextBlock> SubtitleText;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY()
	TObjectPtr<UVerticalBox> StacksBox;

	UPROPERTY()
	TObjectPtr<UButton> TakeAllButton;

	UPROPERTY()
	TObjectPtr<UButton> CloseButton;

	TWeakObjectPtr<AWorldGenerator> ContainerGenerator;
	FIntVector ContainerVoxel = FIntVector::ZeroValue;
	FName ContainerId;
	TArray<FPOIItemStack> Stacks;
};
