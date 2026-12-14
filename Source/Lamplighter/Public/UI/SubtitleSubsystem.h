// LAMPLIGHTER - non-diegetic subtitle channel for important audio cues.
//
// Gameplay and audio code publish a cue; the native subtitle widget owns only presentation.
// The subsystem does not tick and owns no game state beyond the current cue.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SubtitleSubsystem.generated.h"

USTRUCT(BlueprintType)
struct LAMPLIGHTER_API FLamplighterSubtitleCue
{
	GENERATED_BODY()

	/** Short speaker/context label, e.g. "ROCK ELEMENTAL". */
	UPROPERTY(BlueprintReadOnly, Category = "Subtitles")
	FText Speaker;

	/** The line itself; should stay under two rendered lines. */
	UPROPERTY(BlueprintReadOnly, Category = "Subtitles")
	FText Line;

	UPROPERTY(BlueprintReadOnly, Category = "Subtitles")
	float Duration = 4.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Subtitles")
	FLinearColor SpeakerColor = FLinearColor::White;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSubtitleShown, const FLamplighterSubtitleCue&, Cue);

UCLASS()
class LAMPLIGHTER_API USubtitleSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Publish a cue. Repeated identical lines within 0.5 s are ignored to avoid stutter. */
	void ShowSubtitle(
		const FText& Speaker,
		const FText& Line,
		float Duration = 4.0f,
		const FLinearColor& SpeakerColor = FLinearColor::White);

	/** Hide the current cue immediately. */
	UFUNCTION(BlueprintCallable, Category = "Subtitles")
	void ClearSubtitle();

	UFUNCTION(BlueprintPure, Category = "Subtitles")
	bool HasSubtitle() const { return bHasSubtitle; }

	UFUNCTION(BlueprintPure, Category = "Subtitles")
	const FLamplighterSubtitleCue& GetCurrentCue() const { return CurrentCue; }

	UPROPERTY(BlueprintAssignable, Category = "Subtitles")
	FOnSubtitleShown OnSubtitleShown;

	static USubtitleSubsystem* Get(const UObject* WorldContext);

private:
	FLamplighterSubtitleCue CurrentCue;
	bool bHasSubtitle = false;
	FText LastLine;
	double LastShownSeconds = -100.0;
};

