// LAMPLIGHTER - damage vignette and death screen, built in C++.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Combat/DamageTypes.h"
#include "CombatFeedbackWidget.generated.h"

class UBorder;
class UImage;
class UPlayerVitalSystem;
class UTextBlock;

/**
 * Full-screen combat feedback overlay.
 *
 * - a rust flash when the player takes damage, fading over about 1.2 s;
 * - a slow low-health pulse below 25% HP;
 * - a death panel while the player is dead.
 *
 * The widget reads PlayerVitalSystem and never owns gameplay state. It is created by
 * AGameplayPlayerController and bound when the player pawn is possessed.
 */
UCLASS()
class LAMPLIGHTER_API UCombatFeedbackWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UCombatFeedbackWidget(const FObjectInitializer& ObjectInitializer);

	/** Bind to the player's vitals; safe to call again after a respawn/possession change. */
	void BindToVitals(UPlayerVitalSystem* InVitals);

	/** True while a melee hit marker is on screen (diagnostics/tests). */
	UFUNCTION(BlueprintPure, Category = "Combat|Feedback")
	bool IsHitMarkerActive() const { return HitMarkerTime > 0.0f; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

private:
	void BuildLayout();
	void ShowDeath();
	void HideDeath();

	UFUNCTION()
	void HandleHealthChanged(float NewHealth, float MaxHealth, float DamageAmount);

	UFUNCTION()
	void HandlePlayerDied();

	UFUNCTION()
	void HandlePlayerDamaged(EDamageType DamageType, float Amount);

	UFUNCTION()
	void HandleMeleeHit(AActor* Target, float Damage, EDamageType DamageType);

	UPROPERTY()
	TObjectPtr<UBorder> DamageOverlay;

	/** Authored blood splatter driven by the health fraction. */
	UPROPERTY()
	TObjectPtr<UImage> BloodOverlay;

	UPROPERTY()
	TObjectPtr<UBorder> DeathPanel;

	UPROPERTY()
	TObjectPtr<UTextBlock> DeathSubtitle;

	UPROPERTY()
	TObjectPtr<UTextBlock> HitMarker;

	TWeakObjectPtr<UPlayerVitalSystem> Vitals;
	FLinearColor FlashColor = FLinearColor::White;
	FLinearColor CurrentOverlayColor = FLinearColor::Transparent;
	float DamageFlash = 0.0f;
	float PulseTime = 0.0f;
	float HitMarkerTime = 0.0f;
	float VitalsBindRetry = 0.0f;
	float LastAppliedOpacity = -1.0f;
	ESlateVisibility LastAppliedVisibility = ESlateVisibility::Collapsed;
	float LastAppliedBloodOpacity = -1.0f;
	ESlateVisibility LastAppliedBloodVisibility = ESlateVisibility::Collapsed;
	bool bDead = false;
};
