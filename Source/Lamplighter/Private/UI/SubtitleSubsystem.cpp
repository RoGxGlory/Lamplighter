#include "UI/SubtitleSubsystem.h"

#include "Engine/World.h"

void USubtitleSubsystem::ShowSubtitle(
	const FText& Speaker,
	const FText& Line,
	const float Duration,
	const FLinearColor& SpeakerColor)
{
	if (Line.IsEmpty())
	{
		return;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (bHasSubtitle && Line.EqualTo(LastLine) && Now - LastShownSeconds < 0.5)
	{
		return;
	}

	CurrentCue.Speaker = Speaker;
	CurrentCue.Line = Line;
	CurrentCue.Duration = FMath::Clamp(Duration, 1.0f, 10.0f);
	CurrentCue.SpeakerColor = SpeakerColor;
	LastLine = Line;
	LastShownSeconds = Now;
	bHasSubtitle = true;
	OnSubtitleShown.Broadcast(CurrentCue);
}

void USubtitleSubsystem::ClearSubtitle()
{
	bHasSubtitle = false;
}

USubtitleSubsystem* USubtitleSubsystem::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}
	if (const UWorld* World = WorldContext->GetWorld())
	{
		return World->GetSubsystem<USubtitleSubsystem>();
	}
	return nullptr;
}

