#include "UI/CombatFeedbackWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "PlayerVitalSystem.h"
#include "Styling/SlateTypes.h"
#include "UI/LamplighterUIStyle.h"

#define LOCTEXT_NAMESPACE "LamplighterCombatUI"

UCombatFeedbackWidget::UCombatFeedbackWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(false);
}

TSharedRef<SWidget> UCombatFeedbackWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UCombatFeedbackWidget::BuildLayout()
{
	using namespace LamplighterUI;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CombatFeedbackRoot"));
	WidgetTree->RootWidget = Root;

	const auto FillScreen = [](UCanvasPanelSlot* CanvasSlot)
	{
		if (!CanvasSlot)
		{
			return;
		}
		CanvasSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		CanvasSlot->SetOffsets(FMargin(0.0f));
		CanvasSlot->SetAlignment(FVector2D(0.0f, 0.0f));
	};

	// Full-screen rust flash. It is tinted, not a texture: cheap, resolution independent and
	// readable at every aspect ratio.
	DamageOverlay = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DamageOverlay"));
	FLinearColor FlashColor = Rust();
	FlashColor.A = 0.55f;
	DamageOverlay->SetBrushColor(FlashColor);
	DamageOverlay->SetPadding(FMargin(0.0f));
	DamageOverlay->SetRenderOpacity(0.0f);
	DamageOverlay->SetVisibility(ESlateVisibility::Collapsed);
	FillScreen(Root->AddChildToCanvas(DamageOverlay));

	// Death panel.
	DeathPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DeathPanel"));
	FLinearColor DeathColor = Void();
	DeathColor.A = 0.88f;
	DeathPanel->SetBrushColor(DeathColor);
	DeathPanel->SetPadding(FMargin(0.0f));
	DeathPanel->SetHorizontalAlignment(HAlign_Center);
	DeathPanel->SetVerticalAlignment(VAlign_Center);
	DeathPanel->SetVisibility(ESlateVisibility::Collapsed);
	FillScreen(Root->AddChildToCanvas(DeathPanel));

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DeathColumn"));
	DeathPanel->SetContent(Column);

	UTextBlock* Kicker = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DeathKicker"));
	Kicker->SetText(LOCTEXT("DeathKicker", "SIGNAL LOST"));
	Kicker->SetFont(MonoFont(12));
	Kicker->SetColorAndOpacity(FSlateColor(Ash()));
	Kicker->SetJustification(ETextJustify::Center);
	Column->AddChildToVerticalBox(Kicker);

	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DeathTitle"));
	Title->SetText(LOCTEXT("DeathTitle", "YOU DIED"));
	Title->SetFont(DisplayFont(78, 120));
	Title->SetColorAndOpacity(FSlateColor(Bone()));
	Title->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* BoxSlot = Column->AddChildToVerticalBox(Title))
	{
		BoxSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
	}

	DeathSubtitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DeathSubtitle"));
	DeathSubtitle->SetText(LOCTEXT("DeathRespawning", "Respawning..."));
	DeathSubtitle->SetFont(MonoFont(14));
	DeathSubtitle->SetColorAndOpacity(FSlateColor(TextRest()));
	DeathSubtitle->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* BoxSlot = Column->AddChildToVerticalBox(DeathSubtitle))
	{
		BoxSlot->SetPadding(FMargin(0.0f, 18.0f, 0.0f, 0.0f));
	}
}

void UCombatFeedbackWidget::BindToVitals(UPlayerVitalSystem* InVitals)
{
	if (Vitals.Get() == InVitals)
	{
		return;
	}

	if (UPlayerVitalSystem* Previous = Vitals.Get())
	{
		Previous->OnHealthChanged.RemoveDynamic(this, &UCombatFeedbackWidget::HandleHealthChanged);
		Previous->OnPlayerDied.RemoveDynamic(this, &UCombatFeedbackWidget::HandlePlayerDied);
	}

	Vitals = InVitals;
	bDead = false;
	DamageFlash = 0.0f;
	HideDeath();
	if (DamageOverlay)
	{
		DamageOverlay->SetVisibility(ESlateVisibility::Collapsed);
		DamageOverlay->SetRenderOpacity(0.0f);
	}

	if (InVitals)
	{
		InVitals->OnHealthChanged.AddDynamic(this, &UCombatFeedbackWidget::HandleHealthChanged);
		InVitals->OnPlayerDied.AddDynamic(this, &UCombatFeedbackWidget::HandlePlayerDied);
	}
}

void UCombatFeedbackWidget::HandleHealthChanged(
	const float NewHealth,
	const float MaxHealth,
	const float DamageAmount)
{
	if (DamageAmount > 0.0f && NewHealth > 0.0f)
	{
		DamageFlash = FMath::Clamp(DamageAmount / 6.0f, 0.18f, 0.72f);
	}
	if (NewHealth > 0.0f && bDead)
	{
		HideDeath();
	}
}

void UCombatFeedbackWidget::HandlePlayerDied()
{
	bDead = true;
	DamageFlash = 0.0f;
	ShowDeath();
}

void UCombatFeedbackWidget::ShowDeath()
{
	if (!DeathPanel)
	{
		return;
	}

	if (DeathSubtitle)
	{
		const UPlayerVitalSystem* PlayerVitals = Vitals.Get();
		DeathSubtitle->SetText(PlayerVitals && PlayerVitals->bAutoRespawn
			? LOCTEXT("DeathRespawning", "Respawning...")
			: LOCTEXT("DeathNoRespawn", "The dark keeps you."));
	}
	DeathPanel->SetVisibility(ESlateVisibility::Visible);
}

void UCombatFeedbackWidget::HideDeath()
{
	bDead = false;
	if (DeathPanel)
	{
		DeathPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UCombatFeedbackWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// Self-healing binding: the controller may not have possessed the pawn yet when the widget
	// is created. Bind as soon as the owning player has vitals, regardless of call order.
	if (!Vitals.IsValid())
	{
		if (const APlayerController* PC = GetOwningPlayer())
		{
			if (APawn* PlayerPawn = PC->GetPawn())
			{
				if (UPlayerVitalSystem* Found = PlayerPawn->FindComponentByClass<UPlayerVitalSystem>())
				{
					BindToVitals(Found);
				}
			}
		}
	}

	if (!DamageOverlay)
	{
		return;
	}

	PulseTime += InDeltaTime;
	if (DamageFlash > 0.0f)
	{
		DamageFlash = FMath::Max(0.0f, DamageFlash - InDeltaTime / 1.2f);
	}

	float LowHealthPulse = 0.0f;
	if (!bDead)
	{
		if (const UPlayerVitalSystem* PlayerVitals = Vitals.Get())
		{
			if (PlayerVitals->bIsAlive && PlayerVitals->GetHealthPercent() <= 0.25f)
			{
				LowHealthPulse = 0.07f + 0.05f * (0.5f + 0.5f * FMath::Sin(PulseTime * 3.2f));
			}
		}
	}

	const float Opacity = FMath::Max(DamageFlash, LowHealthPulse);
	DamageOverlay->SetRenderOpacity(Opacity);
	DamageOverlay->SetVisibility(Opacity > 0.002f
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed);
}

#undef LOCTEXT_NAMESPACE
