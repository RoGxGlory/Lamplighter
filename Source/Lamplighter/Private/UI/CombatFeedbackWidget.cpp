#include "UI/CombatFeedbackWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Combat/CombatCueRules.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "PlayerVitalSystem.h"
#include "Styling/SlateTypes.h"
#include "UI/CombatOverlayRules.h"
#include "UI/GameSettingsSubsystem.h"
#include "UI/IconLibrary.h"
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
	FLinearColor OverlayTint = Rust();
	OverlayTint.A = 0.55f;
	DamageOverlay->SetBrushColor(OverlayTint);
	DamageOverlay->SetPadding(FMargin(0.0f));
	DamageOverlay->SetRenderOpacity(0.0f);
	DamageOverlay->SetVisibility(ESlateVisibility::Collapsed);
	FillScreen(Root->AddChildToCanvas(DamageOverlay));

	// Authored blood splatter: the HP readout. It sits above the colour flash and below the
	// death panel/hit marker. The texture is white-keyed to alpha in Tools/process_ui_overlays.py.
	if (UTexture2D* BloodTexture = LamplighterIcons::GetOverlay(TEXT("blood_overlay")))
	{
		BloodOverlay = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BloodOverlay"));
		BloodOverlay->SetBrushFromTexture(BloodTexture, false);
		BloodOverlay->SetColorAndOpacity(FLinearColor(0.82f, 0.55f, 0.50f, 1.0f));
		BloodOverlay->SetRenderOpacity(0.0f);
		BloodOverlay->SetVisibility(ESlateVisibility::Collapsed);
		FillScreen(Root->AddChildToCanvas(BloodOverlay));
	}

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

	// Melee hit marker: a small rotated cross at screen centre, independent of the death panel.
	HitMarker = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HitMarker"));
	HitMarker->SetText(FText::FromString(TEXT("+")));
	HitMarker->SetFont(MonoFont(34));
	HitMarker->SetColorAndOpacity(FSlateColor(Bone()));
	HitMarker->SetJustification(ETextJustify::Center);
	HitMarker->SetRenderTransformAngle(45.0f);
	HitMarker->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	HitMarker->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* MarkerSlot = Root->AddChildToCanvas(HitMarker))
	{
		MarkerSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		MarkerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		MarkerSlot->SetPosition(FVector2D(0.0f, 0.0f));
		MarkerSlot->SetAutoSize(true);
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
		Previous->OnPlayerDamaged.RemoveDynamic(this, &UCombatFeedbackWidget::HandlePlayerDamaged);
		Previous->OnPlayerMeleeHit.RemoveDynamic(this, &UCombatFeedbackWidget::HandleMeleeHit);
	}

	Vitals = InVitals;
	bDead = false;
	DamageFlash = 0.0f;
	HitMarkerTime = 0.0f;
	FlashColor = LamplighterCombat::MakeCueSpec(EDamageType::Generic).Color;
	HideDeath();
	if (HitMarker)
	{
		HitMarker->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (DamageOverlay)
	{
		DamageOverlay->SetVisibility(ESlateVisibility::Collapsed);
		DamageOverlay->SetRenderOpacity(0.0f);
	}
	if (BloodOverlay)
	{
		BloodOverlay->SetVisibility(ESlateVisibility::Collapsed);
		BloodOverlay->SetRenderOpacity(0.0f);
		LastAppliedBloodOpacity = 0.0f;
		LastAppliedBloodVisibility = ESlateVisibility::Collapsed;
	}

	if (InVitals)
	{
		InVitals->OnHealthChanged.AddDynamic(this, &UCombatFeedbackWidget::HandleHealthChanged);
		InVitals->OnPlayerDied.AddDynamic(this, &UCombatFeedbackWidget::HandlePlayerDied);
		InVitals->OnPlayerDamaged.AddDynamic(this, &UCombatFeedbackWidget::HandlePlayerDamaged);
		InVitals->OnPlayerMeleeHit.AddDynamic(this, &UCombatFeedbackWidget::HandleMeleeHit);
	}
}

void UCombatFeedbackWidget::NativeDestruct()
{
	if (UPlayerVitalSystem* Previous = Vitals.Get())
	{
		Previous->OnHealthChanged.RemoveDynamic(this, &UCombatFeedbackWidget::HandleHealthChanged);
		Previous->OnPlayerDied.RemoveDynamic(this, &UCombatFeedbackWidget::HandlePlayerDied);
		Previous->OnPlayerDamaged.RemoveDynamic(this, &UCombatFeedbackWidget::HandlePlayerDamaged);
		Previous->OnPlayerMeleeHit.RemoveDynamic(this, &UCombatFeedbackWidget::HandleMeleeHit);
	}
	Super::NativeDestruct();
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

void UCombatFeedbackWidget::HandlePlayerDamaged(const EDamageType DamageType, const float Amount)
{
	if (Amount > 0.0f)
	{
		FlashColor = LamplighterCombat::MakeCueSpec(DamageType).Color;
		if (const UGameSettingsSubsystem* Settings = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UGameSettingsSubsystem>()
			: nullptr)
		{
			FlashColor = LamplighterUI::CriticalIndicatorColor(
				FlashColor, Settings->GetColourblindMode());
		}
	}
}

void UCombatFeedbackWidget::HandleMeleeHit(AActor* Target, float Damage, EDamageType DamageType)
{
	if (Damage <= 0.0f || bDead)
	{
		return;
	}

	HitMarkerTime = 0.28f;
	if (HitMarker)
	{
		HitMarker->SetRenderOpacity(1.0f);
		HitMarker->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UCombatFeedbackWidget::HandlePlayerDied()
{
	bDead = true;
	DamageFlash = 0.0f;
	HitMarkerTime = 0.0f;
	if (HitMarker)
	{
		HitMarker->SetVisibility(ESlateVisibility::Collapsed);
	}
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

	// Self-healing binding: retry at 2 Hz instead of every frame.
	if (!Vitals.IsValid())
	{
		VitalsBindRetry += InDeltaTime;
		if (VitalsBindRetry >= 0.5f)
		{
			VitalsBindRetry = 0.0f;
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
	}

	if (!DamageOverlay)
	{
		return;
	}

	PulseTime += InDeltaTime;

	const UPlayerVitalSystem* PlayerVitals = Vitals.Get();
	const float HealthPercent = PlayerVitals ? PlayerVitals->GetHealthPercent() : 1.0f;
	const bool bLowHealth = !bDead
		&& PlayerVitals
		&& PlayerVitals->bIsAlive
		&& HealthPercent <= 0.25f;

	float BloodOpacity = LamplighterUI::ComputeBloodOverlayOpacity(HealthPercent, bDead);
	if (!bDead && DamageFlash > 0.0f)
	{
		// A fresh hit splashes a little extra blood even when the baseline is still light.
		BloodOpacity = FMath::Max(BloodOpacity, DamageFlash * 0.30f);
	}
	if (!bDead && bLowHealth)
	{
		// Slow arterial pulse at critical health; the authored texture stays static.
		BloodOpacity = FMath::Min(0.88f,
			BloodOpacity + 0.025f * (0.5f + 0.5f * FMath::Sin(PulseTime * 2.6f)));
	}

	// Fast path: nothing visible. Collapse once, then avoid all per-frame widget invalidation.
	if (DamageFlash <= 0.0f && HitMarkerTime <= 0.0f && !bLowHealth && BloodOpacity <= 0.002f)
	{
		if (LastAppliedVisibility != ESlateVisibility::Collapsed)
		{
			DamageOverlay->SetVisibility(ESlateVisibility::Collapsed);
			LastAppliedVisibility = ESlateVisibility::Collapsed;
		}
		if (!FMath::IsNearlyEqual(LastAppliedOpacity, 0.0f, 0.001f))
		{
			DamageOverlay->SetRenderOpacity(0.0f);
			LastAppliedOpacity = 0.0f;
		}
		if (BloodOverlay)
		{
			if (LastAppliedBloodVisibility != ESlateVisibility::Collapsed)
			{
				BloodOverlay->SetVisibility(ESlateVisibility::Collapsed);
				LastAppliedBloodVisibility = ESlateVisibility::Collapsed;
			}
			if (!FMath::IsNearlyEqual(LastAppliedBloodOpacity, 0.0f, 0.001f))
			{
				BloodOverlay->SetRenderOpacity(0.0f);
				LastAppliedBloodOpacity = 0.0f;
			}
		}
		return;
	}

	if (BloodOverlay)
	{
		if (!FMath::IsNearlyEqual(BloodOpacity, LastAppliedBloodOpacity, 0.002f))
		{
			BloodOverlay->SetRenderOpacity(BloodOpacity);
			LastAppliedBloodOpacity = BloodOpacity;
		}
		const ESlateVisibility BloodVisibility = BloodOpacity > 0.002f
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed;
		if (BloodVisibility != LastAppliedBloodVisibility)
		{
			BloodOverlay->SetVisibility(BloodVisibility);
			LastAppliedBloodVisibility = BloodVisibility;
		}
	}

	if (DamageFlash > 0.0f)
	{
		DamageFlash = FMath::Max(0.0f, DamageFlash - InDeltaTime / 1.2f);
	}

	if (HitMarkerTime > 0.0f)
	{
		HitMarkerTime = FMath::Max(0.0f, HitMarkerTime - InDeltaTime);
		if (HitMarker)
		{
			HitMarker->SetRenderOpacity(FMath::Clamp(HitMarkerTime / 0.28f, 0.0f, 1.0f));
			if (HitMarkerTime <= 0.0f)
			{
				HitMarker->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	float LowHealthPulse = 0.0f;
	if (bLowHealth)
	{
		LowHealthPulse = 0.03f + 0.02f * (0.5f + 0.5f * FMath::Sin(PulseTime * 3.2f));
	}

	// The flash keeps the damage category's colour; the low-health pulse falls back to rust.
	FLinearColor DesiredColor = DamageFlash > 0.002f ? FlashColor : LamplighterUI::Rust();
	DesiredColor.A = 0.55f;
	if (!DesiredColor.Equals(CurrentOverlayColor))
	{
		DamageOverlay->SetBrushColor(DesiredColor);
		CurrentOverlayColor = DesiredColor;
	}

	const float Opacity = FMath::Max(DamageFlash, LowHealthPulse);
	if (!FMath::IsNearlyEqual(Opacity, LastAppliedOpacity, 0.002f))
	{
		DamageOverlay->SetRenderOpacity(Opacity);
		LastAppliedOpacity = Opacity;
	}

	const ESlateVisibility DesiredVisibility = Opacity > 0.002f
		? ESlateVisibility::HitTestInvisible
		: ESlateVisibility::Collapsed;
	if (DesiredVisibility != LastAppliedVisibility)
	{
		DamageOverlay->SetVisibility(DesiredVisibility);
		LastAppliedVisibility = DesiredVisibility;
	}
}

#undef LOCTEXT_NAMESPACE
