#include "UI/ReticleWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "ChunkActor.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "UI/GameplayPlayerController.h"
#include "UI/LamplighterUIStyle.h"
#include "VoxelDataTypes.h"
#include "WorldGenerator.h"

namespace
{
	constexpr float TooltipAboveReticle = 14.0f;
	constexpr float TooltipMaxWidth = 260.0f;
	constexpr float TraceSeconds = 0.1f;
	constexpr float TooltipDwellSeconds = 0.12f;
	constexpr float FadeSeconds = 0.15f;
}

UReticleWidget::UReticleWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> UReticleWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UReticleWidget::BuildLayout()
{
	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("ReticleCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	// 4 px dot with a 1 px dark outline: a 6 px dark box with a 4 px bone child.
	UBorder* DotOutline = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("ReticleOutline"));
	DotOutline->SetBrushColor(LamplighterUI::Void());
	DotOutline->SetPadding(FMargin(1.0f));

	UBorder* DotCore = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("ReticleCore"));
	DotCore->SetBrushColor(LamplighterUI::Bone() * 0.9f);
	DotCore->SetPadding(FMargin(0.0f));
	DotOutline->SetContent(DotCore);

	USizeBox* DotSize = WidgetTree->ConstructWidget<USizeBox>(
		USizeBox::StaticClass(), TEXT("ReticleSize"));
	DotSize->SetWidthOverride(6.0f);
	DotSize->SetHeightOverride(6.0f);
	DotSize->SetContent(DotOutline);
	DotWidget = DotSize;
	if (UCanvasPanelSlot* DotSlot = RootCanvas->AddChildToCanvas(DotSize))
	{
		DotSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		DotSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		DotSlot->SetPosition(FVector2D(0.0f, 0.0f));
		DotSlot->SetAutoSize(true);
		DotSlot->SetZOrder(1);
	}

	// Compact block tooltip: 1 px raised edge, 78 % void scrim, icon + mono name/durability.
	UBorder* TooltipEdge = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("BlockTooltipEdge"));
	TooltipEdge->SetBrushColor(LamplighterUI::Raised() * 0.8f);
	TooltipEdge->SetPadding(FMargin(1.0f));

	UBorder* TooltipFill = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("BlockTooltipFill"));
	FLinearColor Scrim = LamplighterUI::Void();
	Scrim.A = 0.88f;
	TooltipFill->SetBrushColor(Scrim);
	TooltipFill->SetPadding(FMargin(8.0f, 4.0f));

	USizeBox* TooltipSize = WidgetTree->ConstructWidget<USizeBox>(
		USizeBox::StaticClass(), TEXT("BlockTooltipSize"));
	TooltipSize->SetMaxDesiredWidth(TooltipMaxWidth);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(
		UHorizontalBox::StaticClass(), TEXT("BlockTooltipRow"));

	USizeBox* TooltipIconBox = WidgetTree->ConstructWidget<USizeBox>(
		USizeBox::StaticClass(), TEXT("BlockTooltipIconSize"));
	TooltipIconBox->SetWidthOverride(24.0f);
	TooltipIconBox->SetHeightOverride(24.0f);

	TooltipIcon = WidgetTree->ConstructWidget<UImage>(
		UImage::StaticClass(), TEXT("BlockTooltipIcon"));
	TooltipIcon->SetVisibility(ESlateVisibility::Hidden);
	TooltipIconBox->SetContent(TooltipIcon);
	if (UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(TooltipIconBox))
	{
		IconSlot->SetVerticalAlignment(VAlign_Center);
		IconSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
	}

	UVerticalBox* TextColumn = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("BlockTooltipText"));
	TooltipName = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("BlockTooltipName"));
	TooltipName->SetFont(LamplighterUI::MonoFont(12));
	TooltipName->SetColorAndOpacity(FSlateColor(LamplighterUI::Bone()));
	TextColumn->AddChildToVerticalBox(TooltipName);

	TooltipDurability = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("BlockTooltipDurability"));
	TooltipDurability->SetFont(LamplighterUI::MonoFont(10));
	TooltipDurability->SetColorAndOpacity(FSlateColor(LamplighterUI::Bone() * 0.62f));
	TextColumn->AddChildToVerticalBox(TooltipDurability);

	if (UHorizontalBoxSlot* TextSlot = Row->AddChildToHorizontalBox(TextColumn))
	{
		TextSlot->SetVerticalAlignment(VAlign_Center);
		TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	TooltipSize->SetContent(Row);
	TooltipFill->SetContent(TooltipSize);
	TooltipEdge->SetContent(TooltipFill);

	TooltipPanel = TooltipEdge;
	TooltipPanel->SetRenderOpacity(0.0f);
	TooltipPanel->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* TooltipSlot = RootCanvas->AddChildToCanvas(TooltipPanel))
	{
		TooltipSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		TooltipSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		TooltipSlot->SetPosition(FVector2D(0.0f, -TooltipAboveReticle));
		TooltipSlot->SetAutoSize(true);
		TooltipSlot->SetZOrder(2);
	}
}

void UReticleWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	TraceAccumulator += InDeltaTime;
	if (TraceAccumulator >= TraceSeconds)
	{
		TraceAccumulator = 0.0f;
		RefreshTarget();
	}

	if (bHasTarget)
	{
		HoverSeconds += InDeltaTime;
	}
	else
	{
		HoverSeconds = 0.0f;
	}

	const float TargetOpacity =
		(bHasTarget && HoverSeconds >= TooltipDwellSeconds) ? 1.0f : 0.0f;
	TooltipOpacity = FMath::FInterpConstantTo(
		TooltipOpacity, TargetOpacity, InDeltaTime, 1.0f / FadeSeconds);

	bool bPanelOpen = false;
	if (const AGameplayPlayerController* GameplayPC =
		Cast<AGameplayPlayerController>(GetOwningPlayer()))
	{
		bPanelOpen = GameplayPC->IsAnyPanelOpen();
	}

	// A one-frame block read while the camera sweeps the sky must not reset the fade. Require the
	// same target to be held for 0.5 s before it counts as an interactable.
	const bool bInteractable = bHasTarget && HoverSeconds >= 0.5f;
	if (bInteractable)
	{
		NoTargetSeconds = 0.0f;
	}
	else
	{
		NoTargetSeconds += InDeltaTime;
	}

	const float DotTarget = bPanelOpen
		? 0.0f
		: ((bInteractable || NoTargetSeconds < 3.0f) ? 1.0f : 0.0f);
	DotOpacity = FMath::FInterpConstantTo(
		DotOpacity, DotTarget, InDeltaTime, 1.0f / FadeSeconds);
	if (DotWidget && !FMath::IsNearlyEqual(DotOpacity, LastAppliedDotOpacity, 0.001f))
	{
		DotWidget->SetRenderOpacity(DotOpacity);
		LastAppliedDotOpacity = DotOpacity;
	}

	if (TooltipPanel)
	{
		if (!FMath::IsNearlyEqual(TooltipOpacity, LastAppliedOpacity, 0.001f))
		{
			TooltipPanel->SetRenderOpacity(TooltipOpacity);
			LastAppliedOpacity = TooltipOpacity;
		}
		const ESlateVisibility TargetVisibility = TooltipOpacity <= 0.01f
			? ESlateVisibility::Collapsed
			: ESlateVisibility::HitTestInvisible;
		if (TooltipPanel->GetVisibility() != TargetVisibility)
		{
			TooltipPanel->SetVisibility(TargetVisibility);
		}
	}
}

void UReticleWidget::RefreshTarget()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		HideTooltip();
		return;
	}

	// The legacy block tooltip also disappears under the inventory/crafting/furnace panels.
	if (const AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
	{
		if (GameplayPC->IsAnyPanelOpen())
		{
			HideTooltip();
			return;
		}
	}

	AWorldGenerator* Generator = CachedGenerator.Get();
	if (!Generator)
	{
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AWorldGenerator> It(World); It; ++It)
			{
				Generator = *It;
				break;
			}
		}
		CachedGenerator = Generator;
	}
	if (!Generator)
	{
		HideTooltip();
		return;
	}

	// One trace only, and no mutation of the placement/mining target state. Use the shared
	// camera-ray helper rather than the legacy cached target so looking at the sky clears it.
	const FIntVector TargetVoxel = AChunkActor::GetGlobalTargetedBlockVoxel(this, PC);
	uint8 HitBlockID = 0;
	if (TargetVoxel.X >= 0
		&& Generator->GetVoxelAt(TargetVoxel.X, TargetVoxel.Y, TargetVoxel.Z, HitBlockID)
		&& HitBlockID != 0)
	{
		const float Durability = Generator->GetBlockDurability(HitBlockID);
		if (!bHasTarget
			|| HitBlockID != CurrentBlockID
			|| !FMath::IsNearlyEqual(Durability, CurrentDurability))
		{
			ApplyTarget(HitBlockID, Durability);
		}
	}
	else
	{
		HideTooltip();
	}
}

void UReticleWidget::ApplyTarget(const uint8 BlockID, const float Durability)
{
	if (!bHasTarget || BlockID != CurrentBlockID)
	{
		HoverSeconds = 0.0f;
	}
	bHasTarget = true;
	CurrentBlockID = BlockID;
	CurrentDurability = Durability;

	if (TooltipName)
	{
		TooltipName->SetText(FText::FromString(FBlockHelpers::GetBlockDisplayName(BlockID)));
	}
	if (TooltipDurability)
	{
		TooltipDurability->SetText(FText::FromString(FString::Printf(
			TEXT("Durability: %d"), FMath::RoundToInt(Durability))));
	}
	if (TooltipIcon)
	{
		if (UTexture2D* Icon = AChunkActor::GetBlockIconTexture(BlockID))
		{
			TooltipIcon->SetBrushFromTexture(Icon, false);
			TooltipIcon->SetVisibility(ESlateVisibility::Visible);
		}
		else
		{
			TooltipIcon->SetVisibility(ESlateVisibility::Hidden);
		}
	}
}

void UReticleWidget::HideTooltip()
{
	bHasTarget = false;
	CurrentBlockID = 0;
	CurrentDurability = -1.0f;
	HoverSeconds = 0.0f;
}
