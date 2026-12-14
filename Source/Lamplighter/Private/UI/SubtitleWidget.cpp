#include "UI/SubtitleWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "UI/GameSettingsSubsystem.h"
#include "UI/LamplighterUIStyle.h"
#include "UI/SubtitleSubsystem.h"

namespace
{
	constexpr float SubtitleWidth = 900.0f;
	constexpr float BottomOffset = 168.0f;
	constexpr float FadeInSeconds = 0.12f;
	constexpr float FadeOutSeconds = 0.25f;
}

USubtitleWidget::USubtitleWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> USubtitleWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void USubtitleWidget::BuildLayout()
{
	using namespace LamplighterUI;

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(
		UCanvasPanel::StaticClass(), TEXT("SubtitleCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	UBorder* Edge = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("SubtitleEdge"));
	Edge->SetBrushColor(Raised() * 0.70f);
	Edge->SetPadding(FMargin(1.0f));

	Panel = WidgetTree->ConstructWidget<UBorder>(
		UBorder::StaticClass(), TEXT("SubtitlePanel"));
	FLinearColor Scrim = Void();
	Scrim.A = 0.82f;
	Panel->SetBrushColor(Scrim);
	Panel->SetPadding(FMargin(18.0f, 9.0f));
	Edge->SetContent(Panel);

	USizeBox* WidthBox = WidgetTree->ConstructWidget<USizeBox>(
		USizeBox::StaticClass(), TEXT("SubtitleWidth"));
	WidthBox->SetMaxDesiredWidth(SubtitleWidth);
	WidthBox->SetContent(Edge);
	RootBox = WidthBox;

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(
		UVerticalBox::StaticClass(), TEXT("SubtitleColumn"));

	SpeakerText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("SubtitleSpeaker"));
	SpeakerText->SetFont(MonoFont(11));
	SpeakerText->SetColorAndOpacity(FSlateColor(Sodium()));
	Column->AddChildToVerticalBox(SpeakerText);

	LineText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("SubtitleLine"));
	LineText->SetFont(UIFont(16));
	LineText->SetColorAndOpacity(FSlateColor(Bone()));
	LineText->SetAutoWrapText(true);
	LineText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* LineSlot = Column->AddChildToVerticalBox(LineText))
	{
		LineSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
	}

	Panel->SetContent(Column);

	RootCanvas->AddChildToCanvas(WidthBox);
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(WidthBox->Slot))
	{
		CanvasSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		CanvasSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		CanvasSlot->SetPosition(FVector2D(0.0f, -BottomOffset));
		CanvasSlot->SetAutoSize(true);
	}

	RootBox->SetRenderOpacity(0.0f);
	RootBox->SetVisibility(ESlateVisibility::Collapsed);
}

void USubtitleWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (USubtitleSubsystem* Subtitles = USubtitleSubsystem::Get(this))
	{
		Subtitles->OnSubtitleShown.RemoveDynamic(this, &USubtitleWidget::HandleSubtitleShown);
		Subtitles->OnSubtitleShown.AddDynamic(this, &USubtitleWidget::HandleSubtitleShown);
		if (Subtitles->HasSubtitle())
		{
			HandleSubtitleShown(Subtitles->GetCurrentCue());
		}
	}
}

void USubtitleWidget::NativeDestruct()
{
	if (USubtitleSubsystem* Subtitles = USubtitleSubsystem::Get(this))
	{
		Subtitles->OnSubtitleShown.RemoveDynamic(this, &USubtitleWidget::HandleSubtitleShown);
	}
	Super::NativeDestruct();
}

void USubtitleWidget::HandleSubtitleShown(const FLamplighterSubtitleCue& Cue)
{
	ApplyCue(Cue);
}

void USubtitleWidget::ApplyCue(const FLamplighterSubtitleCue& Cue)
{
	const UGameSettingsSubsystem* Settings = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UGameSettingsSubsystem>()
		: nullptr;
	if (Settings && !Settings->GetSubtitles())
	{
		HideNow();
		return;
	}

	const float Scale = Settings ? Settings->GetSubtitleSize() : 1.0f;
	SpeakerText->SetFont(LamplighterUI::MonoFont(FMath::RoundToInt(11.0f * Scale)));
	LineText->SetFont(LamplighterUI::UIFont(FMath::RoundToInt(16.0f * Scale)));
	SpeakerText->SetText(Cue.Speaker);
	SpeakerText->SetColorAndOpacity(FSlateColor(Cue.SpeakerColor));
	LineText->SetText(Cue.Line);

	PendingCue = Cue;
	bHasCue = true;
	HoldRemaining = Cue.Duration;
	if (RootBox)
	{
		RootBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void USubtitleWidget::HideNow()
{
	bHasCue = false;
	HoldRemaining = 0.0f;
	Opacity = 0.0f;
	if (RootBox)
	{
		RootBox->SetRenderOpacity(0.0f);
		RootBox->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void USubtitleWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bHasCue)
	{
		return;
	}

	const UGameSettingsSubsystem* Settings = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UGameSettingsSubsystem>()
		: nullptr;
	if (Settings && !Settings->GetSubtitles())
	{
		HideNow();
		return;
	}

	HoldRemaining -= InDeltaTime;
	const float Target = HoldRemaining > 0.0f ? 1.0f : 0.0f;
	const float Rate = Target > Opacity ? 1.0f / FadeInSeconds : 1.0f / FadeOutSeconds;
	Opacity = FMath::FInterpConstantTo(Opacity, Target, InDeltaTime, Rate);

	if (RootBox)
	{
		if (!FMath::IsNearlyEqual(Opacity, LastAppliedOpacity, 0.001f))
		{
			RootBox->SetRenderOpacity(Opacity);
			LastAppliedOpacity = Opacity;
		}
		RootBox->SetVisibility(Opacity <= 0.01f
			? ESlateVisibility::Collapsed
			: ESlateVisibility::HitTestInvisible);
	}

	if (Opacity <= 0.0f)
	{
		bHasCue = false;
	}
}

