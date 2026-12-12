#include "UI/LoadingScreenManager.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "UI/LoadingScreenWidget.h"
#include "WorldGenerator.h"

void ULoadingScreenManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UE_LOG(LogTemp, Log, TEXT("LoadingScreenManager: initialized"));

	FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &ULoadingScreenManager::OnPreLoadMap);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ULoadingScreenManager::OnPostLoadMap);
}

void ULoadingScreenManager::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		World->GetTimerManager().ClearTimer(ReadyPollTimer);
	}

	if (LoadingWidget)
	{
		LoadingWidget->RemoveFromParent();
		LoadingWidget = nullptr;
	}

	Super::Deinitialize();
}

bool ULoadingScreenManager::IsLoadingScreenVisible() const
{
	return LoadingWidget && LoadingWidget->IsInViewport();
}

void ULoadingScreenManager::OnPreLoadMap(const FString& MapName)
{
	UE_LOG(LogTemp, Log, TEXT("LoadingScreenManager: PreLoadMap %s"), *MapName);

	bWaitingForWorld = true;
	bWorldReady = false;
	LoadingStartedAtSeconds = FPlatformTime::Seconds();

	if (!LoadingWidget)
	{
		LoadingWidget = CreateWidget<ULoadingScreenWidget>(GetGameInstance(), ULoadingScreenWidget::StaticClass());
	}

	if (LoadingWidget && !LoadingWidget->IsInViewport())
	{
		LoadingWidget->AddToViewport(1000);
	}
}

void ULoadingScreenManager::OnPostLoadMap(UWorld* LoadedWorld)
{
	UE_LOG(LogTemp, Log, TEXT("LoadingScreenManager: PostLoadMap"));

	// The widget was created in the previous world's viewport; re-add it to the new one and
	// keep it up until the generator reports the whole render ring loaded.
	if (LoadingWidget && bWaitingForWorld)
	{
		if (!LoadingWidget->IsInViewport())
		{
			LoadingWidget->AddToViewport(1000);
		}
		StartReadyPolling();
	}
}

void ULoadingScreenManager::BeginWorldLoad()
{
	UE_LOG(LogTemp, Log, TEXT("LoadingScreenManager: BeginWorldLoad"));

	if (!bWaitingForWorld)
	{
		bWaitingForWorld = true;
		bWorldReady = false;
		LoadingStartedAtSeconds = FPlatformTime::Seconds();
	}

	if (!LoadingWidget)
	{
		LoadingWidget = CreateWidget<ULoadingScreenWidget>(GetGameInstance(), ULoadingScreenWidget::StaticClass());
	}

	if (LoadingWidget && !LoadingWidget->IsInViewport())
	{
		LoadingWidget->AddToViewport(1000);
	}

	StartReadyPolling();
}

void ULoadingScreenManager::StartReadyPolling()
{
	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		World->GetTimerManager().ClearTimer(ReadyPollTimer);
		World->GetTimerManager().SetTimer(
			ReadyPollTimer,
			this,
			&ULoadingScreenManager::CheckWorldReady,
			0.1f,
			true,
			0.0f);
	}
}

void ULoadingScreenManager::NotifyWorldReady()
{
	bWorldReady = true;
	if (IsLoadingScreenVisible())
	{
		StartReadyPolling();
	}
}

void ULoadingScreenManager::CheckWorldReady()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	const double ElapsedSeconds = FPlatformTime::Seconds() - LoadingStartedAtSeconds;

	bool bReady = bWorldReady;
	bool bHasGenerator = false;
	if (!bReady)
	{
		for (TActorIterator<AWorldGenerator> It(World); It; ++It)
		{
			bHasGenerator = true;
			// Wait for the whole render ring, not just the player's feet: this is what avoids
			// showing a half-streamed world behind the loading screen.
			bReady = It->IsWorldLoadComplete();
			break;
		}
	}

	if (bReady && ElapsedSeconds >= 1.5)
	{
		HideLoadingScreen();
		return;
	}

	// Non-voxel maps (main menu, test maps) never spawn a generator; do not lock them behind
	// the loading screen after a short grace period.
	if (!bHasGenerator && ElapsedSeconds > 2.0)
	{
		HideLoadingScreen();
		return;
	}

	if (ElapsedSeconds > 30.0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("LoadingScreenManager: world spawn was not ready after 30 s; hiding the loading screen."));
		HideLoadingScreen();
	}
}

void ULoadingScreenManager::HideLoadingScreen()
{
	if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		World->GetTimerManager().ClearTimer(ReadyPollTimer);
	}

	if (LoadingWidget)
	{
		LoadingWidget->RemoveFromParent();
	}

	bWaitingForWorld = false;
	bWorldReady = false;

	UE_LOG(LogTemp, Log, TEXT("LoadingScreenManager: world ready, loading screen hidden."));
}
