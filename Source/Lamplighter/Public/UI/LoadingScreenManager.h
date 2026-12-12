// LAMPLIGHTER — loading screen manager: shows a UMG widget during level travel and keeps it
// visible until the world generator reports that spawn terrain and collision are ready.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LoadingScreenManager.generated.h"

class ULoadingScreenWidget;

UCLASS()
class LAMPLIGHTER_API ULoadingScreenManager : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** True while the loading widget is on screen. */
	UFUNCTION(BlueprintPure, Category = "Loading")
	bool IsLoadingScreenVisible() const;

	/** True from PreLoadMap until the world reports that its render ring is loaded. */
	UFUNCTION(BlueprintPure, Category = "Loading")
	bool IsWaitingForWorld() const { return bWaitingForWorld; }

	/**
	 * Show the loading screen at the start of a world load. Called by the world generator so
	 * PIE/direct map starts get the same gate as menu travel, where PreLoadMap already did it.
	 */
	void BeginWorldLoad();

	/** Called by the world generator once the player is safely placed on spawn terrain. */
	void NotifyWorldReady();

private:
	void OnPreLoadMap(const FString& MapName);
	void OnPostLoadMap(UWorld* LoadedWorld);
	void StartReadyPolling();
	void CheckWorldReady();
	void HideLoadingScreen();

	UPROPERTY()
	TObjectPtr<ULoadingScreenWidget> LoadingWidget;

	FTimerHandle ReadyPollTimer;
	double LoadingStartedAtSeconds = 0.0;
	bool bWaitingForWorld = false;
	bool bWorldReady = false;
};
