// LAMPLIGHTER - damage vignette and death screen, built in C++.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CombatFeedbackWidget.generated.h"

class UBorder;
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

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildLayout();
	void ShowDeath();
	void HideDeath();

	UFUNCTION()
	void HandleHealthChanged(float NewHealth, float MaxHealth, float DamageAmount);

	UFUNCTION()
	void HandlePlayerDied();

	UPROPERTY()
	TObjectPtr<UBorder> DamageOverlay;

	UPROPERTY()
	TObjectPtr<UBorder> DeathPanel;

	UPROPERTY()
	TObjectPtr<UTextBlock> DeathSubtitle;

	TWeakObjectPtr<UPlayerVitalSystem> Vitals;
	float DamageFlash = 0.0f;
	float PulseTime = 0.0f;
	bool bDead = false;
};
