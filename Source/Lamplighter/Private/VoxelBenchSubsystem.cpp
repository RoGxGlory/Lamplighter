#include "VoxelBenchSubsystem.h"

#include "WorldGenerator.h"
#include "World/EntityRecordSubsystem.h"

#include "DynamicRHI.h"
#include "Blueprint/UserWidget.h"
#include "BlockItemPickup.h"
#include "ChunkActor.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Audio/GameplayAudioSubsystem.h"
#include "Audio/ProceduralSfx.h"
#include "Input/Events.h"
#include "Input/LamplighterInputBindings.h"
#include "InputModifiers.h"
#include "InputMappingContext.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/UObjectIterator.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "MobCharacter.h"
#include "MobSpawnerSystem.h"
#include "DayNightCycleSystem.h"
#include "PlayerVitalSystem.h"
#include "QuickSlotsInventorySystem.h"
#include "UI/ContainerWidget.h"
#include "UI/CraftingWidget.h"
#include "UI/FurnaceWidget.h"
#include "UI/GameplayPlayerController.h"
#include "UI/GameSettingsSubsystem.h"
#include "UI/SubtitleSubsystem.h"
#include "UI/QuickSlotsWidget.h"
#include "UI/ReticleWidget.h"
#include "Blueprint/WidgetTree.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "Stats/Stats.h"
#include "UI/GameSettingsSubsystem.h"
#include "UnrealClient.h"
#include "XPOrbPickup.h"

DEFINE_LOG_CATEGORY_STATIC(LogVoxelBench, Log, All);

namespace
{
	/** Frame budget the voxel benchmark judges samples against (60 FPS). */
	constexpr float FrameBudgetMs = 1000.0f / 60.0f;

	/** Start a run automatically on PIE/standalone start. */
	TAutoConsoleVariable<int32> CVarBenchAutoStart(
		TEXT("mdw.Bench.AutoStart"),
		0,
		TEXT("Start the voxel benchmark automatically when the world begins play (0 = off, 1 = on)."),
		ECVF_Default);

	UVoxelBenchSubsystem* FindBenchSubsystem(UWorld* World)
	{
		return World ? World->GetSubsystem<UVoxelBenchSubsystem>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GBenchStartCommand(
		TEXT("mdw.Bench.Start"),
		TEXT("Start the voxel streaming benchmark. Optional argument: a label used in the CSV file name."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
			[](const TArray<FString>& Args, UWorld* World)
			{
				if (UVoxelBenchSubsystem* Bench = FindBenchSubsystem(World))
				{
					Bench->StartRecording(Args.Num() > 0 ? Args[0] : FString(TEXT("run")));
				}
			}));

	FAutoConsoleCommandWithWorldAndArgs GBenchStopCommand(
		TEXT("mdw.Bench.Stop"),
		TEXT("Stop the voxel streaming benchmark and write the CSV."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
			[](const TArray<FString>& Args, UWorld* World)
			{
				if (UVoxelBenchSubsystem* Bench = FindBenchSubsystem(World))
				{
					Bench->StopRecording();
				}
			}));

	FAutoConsoleCommandWithWorldAndArgs GBenchMarkerCommand(
		TEXT("mdw.Bench.Marker"),
		TEXT("Insert a labelled sample into the running voxel benchmark, e.g. mdw.Bench.Marker turn-north."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
			[](const TArray<FString>& Args, UWorld* World)
			{
				if (UVoxelBenchSubsystem* Bench = FindBenchSubsystem(World))
				{
					Bench->AddMarker(Args.Num() > 0 ? Args[0] : FString(TEXT("marker")));
				}
			}));

	/** CSV escapes nothing, so a comma in free text would silently add a column. */
	FString SanitizeCell(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT(","), TEXT(";"));
		Out.ReplaceInline(TEXT("\n"), TEXT(" "));
		Out.ReplaceInline(TEXT("\r"), TEXT(" "));
		return Out;
	}
}

void UVoxelBenchSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Rows.Reserve(16384);
	FrameTimesMs.Reserve(16384);
}

void UVoxelBenchSubsystem::Deinitialize()
{
	if (bRecording)
	{
		UE_LOG(LogVoxelBench, Warning, TEXT("Voxel benchmark still recording at shutdown; flushing the samples collected so far."));
		FlushToDisk();
		bRecording = false;
	}

	Super::Deinitialize();
}

void UVoxelBenchSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const bool bFromCommandLine = FParse::Param(FCommandLine::Get(), TEXT("VoxelBench"));
	if (!bFromCommandLine && CVarBenchAutoStart.GetValueOnGameThread() == 0)
	{
		return;
	}

	FString Label = bFromCommandLine ? FString(TEXT("cmdline")) : FString(TEXT("cvar"));
	FParse::Value(FCommandLine::Get(), TEXT("VoxelBenchLabel="), Label);

	float WarmupSeconds = 0.0f;
	const bool bWarmupSpecified = FParse::Value(FCommandLine::Get(), TEXT("VoxelBenchWarmup="), WarmupSeconds);
	FParse::Value(FCommandLine::Get(), TEXT("VoxelBenchFrames="), AutoStopAfterFrames);
	FParse::Value(FCommandLine::Get(), TEXT("VoxelBenchSeconds="), AutoStopAfterSeconds);
	FParse::Value(FCommandLine::Get(), TEXT("VoxelBenchTravelSpeed="), BenchTravelSpeed);
	bBenchWalk = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchWalk"));
	bBenchJump = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchJump"));
	bBenchNoUI = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchNoUI"));
	FParse::Value(FCommandLine::Get(), TEXT("VoxelBenchNoUIAtFrame="), NoUIAtFrame);
	FParse::Value(FCommandLine::Get(), TEXT("VoxelBenchGiveItem="), BenchGiveItem);
	bBenchClearInventory = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchClearInventory"));
	bBenchOpenInventory = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchOpenInventory"));
	bBenchPowerTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchPowerTest"));
	bBenchPowerShedTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchPowerShed"));
	bBenchPurgePower = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchPurgePower"));
	bBenchFurnaceTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchFurnaceTest"));
	bBenchFurnaceShow = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchFurnaceShow"));
	bBenchContainerTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchContainerTest"));
	bBenchMenuShots = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchMenuShots"));
	bBenchInputTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchInputTest"));
	bBenchEnhancedInputTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchEnhancedInputTest"));
	bBenchMovementTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchMovementTest"));
	bBenchFeedbackTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchFeedbackTest"));
	bBenchEnhancedPersistSet = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchEnhancedPersistSet"));
	bBenchEnhancedPersistCheck = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchEnhancedPersistCheck"));
	bBenchMovePersistSet = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchMovePersistSet"));
	bBenchMovePersistCheck = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchMovePersistCheck"));
	bBenchInputRebind = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchInputRebind"));
	bBenchInputPersistSet = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchInputPersistSet"));
	bBenchInputPersistCheck = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchInputPersistCheck"));
	bBenchControlsShot = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchControlsShot"));
	bBenchLowHpShot = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchLowHpShot"));
	bBenchEcologyAudit = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchEcologyAudit"));
	bBenchCombatTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchCombatTest"));
	bBenchHudShot = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchHudShot"));
	bBenchIconGallery = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchIconGallery"));
	bBenchIconGalleryBlocks = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchIconGalleryBlocks"));
	bBenchDumpHud = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchDumpHud"));
	bBenchCraftTest = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchCraftTest"));
	bBenchCraftDrag = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchCraftDrag"));
	bBenchCraftSplit = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchCraftSplit"));
	bBenchInventoryDrag = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchInventoryDrag"));
	bBenchInventoryCraft = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchInventoryCraft"));
	bBenchRecipeBook = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchRecipeBook"));
	bBenchPlaceTable = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchPlaceTable"));
	bBenchPurgeTables = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchPurgeTables"));
	bBenchPurgeFurnaces = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchPurgeFurnaces"));
	bQuitWhenDone = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchQuit"));
	bApplyGodMode = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchGod"));
	bNoMobs = FParse::Param(FCommandLine::Get(), TEXT("VoxelBenchNoMobs"));

	FString PoseText;
	// Commas are command-line separators by default; keep them inside the pose value.
	if (FParse::Value(FCommandLine::Get(), TEXT("VoxelBenchPose="), PoseText, /*bShouldStopOnSeparator=*/false))
	{
		TArray<FString> Parts;
		PoseText.ParseIntoArray(Parts, TEXT(","), /*CullEmpty=*/true);
		if (Parts.Num() >= 3)
		{
			BenchPoseLocation = FVector(
				FCString::Atof(*Parts[0]),
				FCString::Atof(*Parts[1]),
				FCString::Atof(*Parts[2]));
			if (Parts.Num() >= 5)
			{
				BenchPoseRotation = FRotator(FCString::Atof(*Parts[4]), FCString::Atof(*Parts[3]), 0.0f);
			}
			bHasBenchPose = true;
		}
	}
	UE_LOG(LogVoxelBench, Display,
		TEXT("Voxel benchmark pose: has=%d loc=%s rot=%s."),
		bHasBenchPose ? 1 : 0,
		*BenchPoseLocation.ToString(),
		*BenchPoseRotation.ToString());

	if (bWarmupSpecified)
	{
		// Standalone steady-state runs must not sample the loading screen.
		bAutoStartPending = true;
		bWarmupWaitsForLoad = true;
		WarmupRemainingSeconds = FMath::Max(0.0f, WarmupSeconds);
		PendingLabel = Label;
		UE_LOG(LogVoxelBench, Display,
			TEXT("Voxel benchmark auto-run '%s': waiting for world load then %.1f s warmup, %d frames, %.0f s, travel=%.0f cm/s, walk=%d, quit=%d."),
			*PendingLabel, WarmupRemainingSeconds, AutoStopAfterFrames, AutoStopAfterSeconds, BenchTravelSpeed, bBenchWalk ? 1 : 0, bQuitWhenDone ? 1 : 0);
		return;
	}

	StartRecording(Label);
}

bool UVoxelBenchSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	// The editor preview world has no gameplay streaming; only sample real runs.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UVoxelBenchSubsystem::IsTickable() const
{
	// Zero cost when idle: an idle subsystem is not ticked at all.
	return (bRecording || bAutoStartPending) && !IsTemplate();
}

TStatId UVoxelBenchSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVoxelBenchSubsystem, STATGROUP_Tickables);
}

AWorldGenerator* UVoxelBenchSubsystem::ResolveGenerator()
{
	if (AWorldGenerator* Cached = CachedGenerator.Get())
	{
		return Cached;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	AWorldGenerator* Found = nullptr;
	for (TActorIterator<AWorldGenerator> It(World); It; ++It)
	{
		Found = *It;
		break;
	}

	CachedGenerator = Found;
	return Found;
}

void UVoxelBenchSubsystem::ApplyBenchPose()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}

	UE_LOG(LogVoxelBench, Display,
		TEXT("Voxel benchmark applying pose to %s at %s (was %s)."),
		*Pawn->GetName(),
		*BenchPoseLocation.ToString(),
		*Pawn->GetActorLocation().ToString());

	Pawn->SetActorLocation(BenchPoseLocation, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
	{
		Movement->StopMovementImmediately();
		// Walk runs keep real gravity/collision; the others freeze the pose.
		Movement->SetMovementMode(bBenchWalk ? MOVE_Walking : MOVE_None);
	}
	PC->SetControlRotation(BenchPoseRotation);
}

void UVoxelBenchSubsystem::ApplyGroundedBenchPose()
{
	UWorld* World = GetWorld();
	AWorldGenerator* Generator = ResolveGenerator();
	if (!World || !Generator)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}

	int32 VX = 0, VY = 0, VZ = 0;
	Generator->WorldLocationToVoxelCoord(BenchPoseLocation, VX, VY, VZ);
	const int32 Height = Generator->GetHeightAtVoxel(VX, VY);
	const float Scale = Generator->GetBlockScale();

	float HalfHeight = 88.0f;
	if (const ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		if (const UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
		{
			HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
	}

	FVector Location = BenchPoseLocation;
	if (Height >= 0)
	{
		Location.Z = (Height + 1) * Scale + HalfHeight + 2.0f;
	}

	Pawn->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	Pawn->SetActorRotation(FRotator(0.0f, BenchPoseRotation.Yaw, 0.0f));
	if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
	{
		Movement->StopMovementImmediately();
		Movement->SetMovementMode(MOVE_Walking);
	}
	PC->SetControlRotation(BenchPoseRotation);

	UE_LOG(LogVoxelBench, Display,
		TEXT("Voxel benchmark grounded pose at %s (surface height %d)."),
		*Location.ToString(), Height);
}

bool UVoxelBenchSubsystem::FindFlatWalkPose(FVector& OutLocation) const
{
	AWorldGenerator* Generator = const_cast<UVoxelBenchSubsystem*>(this)->ResolveGenerator();
	if (!Generator)
	{
		return false;
	}

	int32 CenterX = 0, CenterY = 0, CenterZ = 0;
	Generator->WorldLocationToVoxelCoord(BenchPoseLocation, CenterX, CenterY, CenterZ);
	const float Scale = Generator->GetBlockScale();
	constexpr int32 RunLength = 20;

	for (int32 Radius = 0; Radius <= 48; Radius += 2)
	{
		for (int32 DY = -Radius; DY <= Radius; DY += 2)
		{
			for (int32 DX = -Radius; DX <= Radius; DX += 2)
			{
				const int32 X = CenterX + DX;
				const int32 Y = CenterY + DY;
				const int32 Height = Generator->GetHeightAtVoxel(X, Y);
				if (Height < 0)
				{
					continue;
				}

				bool bFlat = true;
				for (int32 Step = 0; Step < RunLength && bFlat; ++Step)
				{
					if (Generator->GetHeightAtVoxel(X + Step, Y) != Height)
					{
						bFlat = false;
						break;
					}
					uint8 Above1 = 1;
					uint8 Above2 = 1;
					if (!Generator->GetVoxelAt(X + Step, Y, Height + 1, Above1)
						|| !Generator->GetVoxelAt(X + Step, Y, Height + 2, Above2)
						|| Above1 != 0 || Above2 != 0)
					{
						bFlat = false;
					}
				}

				if (bFlat)
				{
					OutLocation = FVector(
						(X + 0.5f) * Scale,
						(Y + 0.5f) * Scale,
						(Height + 1) * Scale + 100.0f);
					return true;
				}
			}
		}
	}

	return false;
}

void UVoxelBenchSubsystem::Tick(float DeltaTime)
{
	AWorldGenerator* Generator = ResolveGenerator();
	if (!Generator)
	{
		return;
	}

	if (!bRecording)
	{
		if (!bAutoStartPending)
		{
			return;
		}

		if (!bEarlySetupApplied)
		{
			bEarlySetupApplied = true;
			if (UWorld* World = GetWorld())
			{
				// Apply the gameplay controls before the loading gate and warmup: mobs must not
				// kill the god-mode-less pawn while the world is still streaming.
				if (bApplyGodMode)
				{
					GEngine->Exec(World, TEXT("god"));
				}
				if (bNoMobs)
				{
					if (AWorldGenerator* BenchGenerator = ResolveGenerator())
					{
						if (UMobSpawnerSystem* Spawner = BenchGenerator->FindComponentByClass<UMobSpawnerSystem>())
						{
							Spawner->SetComponentTickEnabled(false);
						}
					}
					if (UEntityRecordSubsystem* Records = World->GetSubsystem<UEntityRecordSubsystem>())
					{
						// Entity records activate independently of the spawner; stop them too or
						// persistent mobs reappear during the benchmark.
						Records->StopActivationTimer();
					}
					for (TActorIterator<AMobCharacter> It(World); It; ++It)
					{
						It->Destroy();
					}
					if (bBenchNoUI)
					{
						TArray<UUserWidget*> Widgets;
						for (TObjectIterator<UUserWidget> It; It; ++It)
						{
							if (It->GetWorld() == World)
							{
								Widgets.Add(*It);
							}
						}
						for (UUserWidget* Widget : Widgets)
						{
							Widget->RemoveFromParent();
						}
					}
					for (TActorIterator<ABlockItemPickup> It(World); It; ++It)
					{
						It->Destroy();
					}
					for (TActorIterator<AXPOrbPickup> It(World); It; ++It)
					{
						It->Destroy();
					}
				}
			}
		}

		if (bWarmupWaitsForLoad)
		{
			static double LastWarmupLogSeconds = 0.0;
			const double NowSeconds = FPlatformTime::Seconds();
			if (NowSeconds - LastWarmupLogSeconds >= 1.0)
			{
				LastWarmupLogSeconds = NowSeconds;
				UE_LOG(LogVoxelBench, Display,
					TEXT("Warmup gate: generatorValid=%d loadComplete=%d warmupLeft=%.2f world=%s."),
					Generator != nullptr ? 1 : 0,
					(Generator && Generator->IsWorldLoadComplete()) ? 1 : 0,
					WarmupRemainingSeconds,
					GetWorld() ? *GetWorld()->GetName() : TEXT("none"));
			}

			if (!Generator->IsWorldLoadComplete())
			{
				return;
			}

			// Move to the authored pose first, then wait for the ring around the pose to load
			// before the warmup. Otherwise the first recorded seconds are the old ring
			// streaming and a different saved player location leaks into every run.
			if (bHasBenchPose && !bBenchPoseApplied)
			{
				ApplyBenchPose();
				bBenchPoseApplied = true;
				return;
			}

			if (WarmupRemainingSeconds > 0.0f)
			{
				WarmupRemainingSeconds = FMath::Max(0.0f, WarmupRemainingSeconds - DeltaTime);
				return;
			}
		}

		bAutoStartPending = false;
		bWarmupWaitsForLoad = false;

		StartRecording(PendingLabel.IsEmpty() ? FString(TEXT("auto")) : PendingLabel);
		return;
	}

	// Fly forward through the world to exercise streaming generation and mesh publication.
	if (BenchTravelSpeed > 0.0f)
	{
		if (UWorld* World = GetWorld())
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (APawn* Pawn = PC->GetPawn())
				{
					FVector Location = Pawn->GetActorLocation();
					Location.X += BenchTravelSpeed * DeltaTime;
					// Keep the authored altitude: the fly pass measures streaming, not gravity.
					Location.Z = BenchPoseLocation.Z;
					Pawn->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
		}
	}

	// Walk with the real character movement: gravity, capsule sweeps and chunk collision.
	if (bBenchWalk)
	{
		if (UWorld* World = GetWorld())
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (APawn* Pawn = PC->GetPawn())
				{
					Pawn->AddMovementInput(FVector(1.0f, 0.0f, 0.0f), 1.0f);
					if (bBenchJump)
					{
						if (ACharacter* Character = Cast<ACharacter>(Pawn))
						{
							if (Character->CanJump())
							{
								Character->Jump();
							}
						}
					}
				}
			}
		}
	}

	if (!bBenchSetupApplied)
	{
		bBenchSetupApplied = true;
		UWorld* World = GetWorld();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (Pawn && bBenchClearInventory)
		{
			UQuickSlotsInventorySystem::ClearAllQuickSlots();
		}
		if (Pawn && !BenchGiveItem.IsEmpty())
		{
			FString ItemText;
			FString CountText;
			if (BenchGiveItem.Split(TEXT(":"), &ItemText, &CountText))
			{
				const int32 ItemID = FCString::Atoi(*ItemText);
				const int32 Count = FMath::Max(1, FCString::Atoi(*CountText));
				int32 Remaining = 0;
				UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
					Pawn, ItemID, Count, Remaining);
			}
		}
		if (bBenchOpenInventory)
		{
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				GameplayPC->ToggleInventory();
			}
		}
		if ((bBenchIconGallery || bBenchIconGalleryBlocks) && Pawn)
		{
			// One item per family so the inventory capture shows the whole authored icon set.
			UE_LOG(LogVoxelBench, Display, TEXT("IconGallery: clearing quick slots."));
			UQuickSlotsInventorySystem::ClearAllQuickSlots();
			TArray<int32> GalleryItems;
			if (bBenchIconGalleryBlocks)
			{
				GalleryItems = {15, 16, 28, 29, 30, 31, 1001, 1003, 1005};
			}
			else
			{
				GalleryItems = {1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 1009};
			}
			for (const int32 ItemID : GalleryItems)
			{
				int32 Remaining = 0;
				const int32 Added = UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
					Pawn, ItemID, 8, Remaining);
				UE_LOG(LogVoxelBench, Display,
					TEXT("IconGallery: item %d added=%d remaining=%d."), ItemID, Added, Remaining);
			}
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				UE_LOG(LogVoxelBench, Display, TEXT("IconGallery: opening inventory."));
				GameplayPC->ToggleInventory();
				UE_LOG(LogVoxelBench, Display, TEXT("IconGallery: inventory toggled."));
			}
		}
		if (bBenchPowerTest)
		{
			ResolveGenerator()->DebugBuildPowerNetwork();
		}
		if (bBenchPowerShedTest)
		{
			// Five lamps total, battery pre-charged so the offline pass has 3 EU/s to shed.
			ResolveGenerator()->DebugBuildPowerNetwork(4, 600.0f);
		}
		if (bBenchPurgePower)
		{
			ResolveGenerator()->PurgePowerTestNetwork();
			ResolveGenerator()->SaveWorld();
		}
		if (bBenchFurnaceTest && Pawn)
		{
			AWorldGenerator* BenchGenerator = ResolveGenerator();
			const FIntVector BenchFurnaceVoxel(0, 0, 0);
			int32 Remaining = 0;
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 7, 8, Remaining);
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 1005, 8, Remaining);
			BenchGenerator->ServiceFurnaceFromInventoryAtVoxel(Pawn, BenchFurnaceVoxel);
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				if (UFurnaceWidget* Furnace = GameplayPC->GetFurnaceWidget())
				{
					Furnace->ShowFurnace(BenchGenerator, BenchFurnaceVoxel);
				}
			}
		}
		if (bBenchFurnaceShow)
		{
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				if (UFurnaceWidget* Furnace = GameplayPC->GetFurnaceWidget())
				{
					Furnace->ShowFurnace(ResolveGenerator(), FIntVector(0, 0, 0));
				}
			}
		}
		if (bBenchContainerTest)
		{
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				if (UContainerWidget* Container = GameplayPC->GetContainerWidget())
				{
					TArray<FPOIItemStack> Contents;
					FPOIItemStack Diamonds;
					Diamonds.BlockID = static_cast<uint8>(EBlockType::Diamond_Ore);
					Diamonds.Count = 1;
					Contents.Add(Diamonds);
					FPOIItemStack Blocks;
					Blocks.BlockID = static_cast<uint8>(EBlockType::Diamond_Block);
					Blocks.Count = 2;
					Contents.Add(Blocks);
					FPOIItemStack Torches;
					Torches.BlockID = static_cast<uint8>(EBlockType::Torch);
					Torches.Count = 6;
					Contents.Add(Torches);
					Container->ShowContainer(
						ResolveGenerator(),
						FIntVector::ZeroValue,
						FName(TEXT("Reliquary")),
						Contents);
				}
			}
		}
		if (bBenchCraftTest && Pawn)
		{
			int32 Remaining = 0;
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 6, 8, Remaining);
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				if (UCraftingWidget* Crafting = GameplayPC->GetCraftingWidget())
				{
					BenchCraftingWidget = Crafting;
					Crafting->ShowCraftingTable(ResolveGenerator());
					// A 2x2 plank block -> crafting table preview.
					Crafting->PlaceItemInGrid(0, 6, 1);
					Crafting->PlaceItemInGrid(1, 6, 1);
					Crafting->PlaceItemInGrid(3, 6, 1);
					Crafting->PlaceItemInGrid(4, 6, 1);
				}
			}
		}
		if (bBenchCraftDrag && Pawn)
		{
			int32 Remaining = 0;
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 6, 8, Remaining);
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 3, 3, Remaining);
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				if (UCraftingWidget* Crafting = GameplayPC->GetCraftingWidget())
				{
					BenchCraftingWidget = Crafting;
					Crafting->ShowCraftingTable(ResolveGenerator());
				}
			}
		}
		if (bBenchCraftSplit && Pawn)
		{
			int32 Remaining = 0;
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 6, 7, Remaining);
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				if (UCraftingWidget* Crafting = GameplayPC->GetCraftingWidget())
				{
					BenchCraftingWidget = Crafting;
					Crafting->ShowCraftingTable(ResolveGenerator());
				}
			}
		}
		if (bBenchInventoryDrag && Pawn)
		{
			int32 Remaining = 0;
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 6, 8, Remaining);
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 3, 3, Remaining);
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				GameplayPC->ToggleInventory();
			}
		}
		if (bBenchInventoryCraft && Pawn)
		{
			int32 Remaining = 0;
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 6, 8, Remaining);
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				GameplayPC->ToggleInventory();
			}
		}
		if (bBenchRecipeBook && Pawn)
		{
			int32 Remaining = 0;
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 6, 8, Remaining);
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 3, 8, Remaining);
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				if (UCraftingWidget* Crafting = GameplayPC->GetCraftingWidget())
				{
					BenchCraftingWidget = Crafting;
					Crafting->ShowCraftingTable(ResolveGenerator());
				}
			}
		}
		if ((bBenchPlaceTable || bBenchEnhancedInputTest || bBenchFeedbackTest) && Pawn)
		{
			int32 Remaining = 0;
			UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(Pawn, 15, 1, Remaining);
			if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
			{
				GameplayPC->bCppOwnsPlacement = true;
				if (UUserWidget* Hud = UQuickSlotsInventorySystem::ResolveQuickSlotsWidget(Pawn))
				{
					UQuickSlotsInventorySystem::SetSelectedQuickSlotIndex(Hud, 0);
				}
			}
		}
		if (bBenchPurgeTables && Pawn)
		{
			const int32 Removed = ResolveGenerator()->PurgePlacedTables();
			UE_LOG(LogVoxelBench, Display, TEXT("PurgeTables: removed %d crafting table block(s)."), Removed);
		}
		if (bBenchPurgeFurnaces)
		{
			AWorldGenerator* BenchGenerator = ResolveGenerator();
			if (BenchGenerator && BenchGenerator->CraftingSmeltingSystem)
			{
				const int32 Before = BenchGenerator->CraftingSmeltingSystem->GetAllItemFurnaces().Num();
				BenchGenerator->CraftingSmeltingSystem->ClearItemFurnaces();
				BenchGenerator->SaveWorld();
				UE_LOG(LogVoxelBench, Display,
					TEXT("PurgeFurnaces: cleared %d per-voxel furnace state(s)."), Before);
			}
		}
	}

	if (bBenchPowerTest || bBenchPowerShedTest)
	{
		if (Rows.Num() == 200)
		{
			ResolveGenerator()->DebugStopGenerator();
		}
		if (Rows.Num() > 0 && Rows.Num() % 100 == 0)
		{
			ResolveGenerator()->DebugReportPowerNetwork();
		}
		if (bBenchPowerTest && Rows.Num() == 250)
		{
			FScreenshotRequest::RequestScreenshot(TEXT("light-02d-battery"), false, false);
		}
		if (Rows.Num() == 350)
		{
			ResolveGenerator()->DebugRemovePowerNetwork();
		}
	}

	if (bBenchFurnaceTest && Rows.Num() == 200)
	{
		// Include Slate/UMG so the native furnace panel is in the capture.
		FScreenshotRequest::RequestScreenshot(TEXT("furnace-panel"), true, false);
	}
	if (bBenchFurnaceShow && Rows.Num() == 200)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("furnace-restored"), true, false);
	}
	if (bBenchContainerTest && Rows.Num() == 200)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("container-panel"), true, false);
	}
	if (bBenchOpenInventory && Rows.Num() == 150)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("inventory-panel"), true, false);
	}
	if (bBenchMenuShots && Rows.Num() == 100)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugPauseMenu();
		}
	}
	if (bBenchMenuShots && Rows.Num() == 140)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("pause-menu"), true, false);
	}
	if (bBenchMenuShots && Rows.Num() == 180)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugSettingsPanel();
		}
	}
	if (bBenchMenuShots && Rows.Num() == 240)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("settings-panel"), true, false);
	}
	if (bBenchInputTest && Rows.Num() == 55)
	{
		const TCHAR* Contexts[] = {
			TEXT("/Game/Input/IMC_Default.IMC_Default"),
			TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook"),
			TEXT("/Game/Variant_Horror/Input/IMC_Horror.IMC_Horror"),
			TEXT("/Game/Input/IMC_UI.IMC_UI")
		};
		for (const TCHAR* ContextPath : Contexts)
		{
			if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(nullptr, ContextPath))
			{
				for (const FEnhancedActionKeyMapping& Mapping : IMC->GetMappings())
				{
					const FString ActionName = Mapping.Action
						? Mapping.Action->GetName()
						: FString(TEXT("None"));
					if (ActionName.Contains(TEXT("IA_Move")))
					{
						FString Modifiers;
						for (const TObjectPtr<UInputModifier>& Modifier : Mapping.Modifiers)
						{
							Modifiers += Modifier
								? Modifier->GetClass()->GetName()
								: FString(TEXT("None"));
							Modifiers += TEXT("|");
						}
						UE_LOG(LogVoxelBench, Display,
							TEXT("InputTest: IMC %s %s key=%s mods=%s."),
							*IMC->GetName(), *ActionName, *Mapping.Key.ToString(),
							Modifiers.IsEmpty() ? TEXT("none") : *Modifiers);
					}
				}
			}
		}
	}
	if (bBenchInputTest && Rows.Num() == 60)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			auto PressKey = [GameplayPC](const FKey& Key)
			{
				GameplayPC->DebugPressKey(Key);
			};

			UQuickSlotsWidget* HUD = GameplayPC->GetQuickSlotsWidget();
			auto SelectedSlot = [HUD]()
			{
				return UQuickSlotsInventorySystem::GetSelectedQuickSlotIndex(HUD) + 1;
			};

			PressKey(EKeys::Five);
			UE_LOG(LogVoxelBench, Display, TEXT("InputTest: key 5 -> slot %d."), SelectedSlot());
			PressKey(EKeys::Seven);
			UE_LOG(LogVoxelBench, Display, TEXT("InputTest: key 7 -> slot %d."), SelectedSlot());

			PressKey(EKeys::E);
			UE_LOG(LogVoxelBench, Display, TEXT("InputTest: E -> inventory open=%d."),
				GameplayPC->IsInventoryOpen() ? 1 : 0);
			PressKey(EKeys::E);
			UE_LOG(LogVoxelBench, Display, TEXT("InputTest: E again -> inventory open=%d."),
				GameplayPC->IsInventoryOpen() ? 1 : 0);
			PressKey(EKeys::E);
			PressKey(EKeys::Tab);
			UE_LOG(LogVoxelBench, Display, TEXT("InputTest: E then Tab -> inventory open=%d."),
				GameplayPC->IsInventoryOpen() ? 1 : 0);

			if (bBenchInputRebind)
			{
				if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
				{
					Bindings->SetKey(ELamplighterInputAction::QuickSlot3, EKeys::Q);
					UE_LOG(LogVoxelBench, Display,
						TEXT("InputTest: rebound slot 3 to %s (saved to GameUserSettings.ini)."),
						*Bindings->GetKey(ELamplighterInputAction::QuickSlot3).ToString());

					PressKey(EKeys::Seven);
					PressKey(EKeys::Three);
					UE_LOG(LogVoxelBench, Display,
						TEXT("InputTest: old key 3 -> slot %d (must stay 7)."), SelectedSlot());
					PressKey(EKeys::Q);
					UE_LOG(LogVoxelBench, Display,
						TEXT("InputTest: new key Q -> slot %d (must be 3)."), SelectedSlot());

					// Q already belongs to slot 3, so rebinding slot 4 to Q must swap the two keys.
					Bindings->SetKey(ELamplighterInputAction::QuickSlot4, EKeys::Q);
					UE_LOG(LogVoxelBench, Display,
						TEXT("InputTest: conflict swap -> slot 3=%s, slot 4=%s."),
						*Bindings->GetKey(ELamplighterInputAction::QuickSlot3).ToString(),
						*Bindings->GetKey(ELamplighterInputAction::QuickSlot4).ToString());
					PressKey(EKeys::Four);
					UE_LOG(LogVoxelBench, Display,
						TEXT("InputTest: key 4 after swap -> slot %d (must be 3)."), SelectedSlot());
				}
			}

			PressKey(EKeys::One);
			UE_LOG(LogVoxelBench, Display,
				TEXT("InputTest: slot 1 before drop = item %d x%d, selected=%d."),
				UQuickSlotsInventorySystem::GetQuickSlotItemID(0),
				UQuickSlotsInventorySystem::GetQuickSlotItemCount(0),
				SelectedSlot());
			PressKey(EKeys::A);
			UE_LOG(LogVoxelBench, Display,
				TEXT("InputTest: after A, slot 1 = item %d x%d (selected=%d)."),
				UQuickSlotsInventorySystem::GetQuickSlotItemID(0),
				UQuickSlotsInventorySystem::GetQuickSlotItemCount(0),
				SelectedSlot());

			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				Bindings->ResetToDefaults();
			}
			UE_LOG(LogVoxelBench, Display, TEXT("InputTest: default bindings restored."));
		}
	}
	if ((bBenchInputPersistSet || bBenchInputPersistCheck) && Rows.Num() == 60)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				if (bBenchInputPersistSet)
				{
					Bindings->SetKey(ELamplighterInputAction::Inventory, EKeys::K);
					UE_LOG(LogVoxelBench, Display,
						TEXT("PersistSet: Inventory=K written to GameUserSettings.ini."));
				}
				else
				{
					UE_LOG(LogVoxelBench, Display,
						TEXT("PersistCheck: loaded Inventory=%s (expected K)."),
						*Bindings->GetKey(ELamplighterInputAction::Inventory).ToString());
					GameplayPC->DebugPressKey(EKeys::K);
					UE_LOG(LogVoxelBench, Display,
						TEXT("PersistCheck: key K -> inventory open=%d."),
						GameplayPC->IsInventoryOpen() ? 1 : 0);
					Bindings->ResetToDefaults();
					UE_LOG(LogVoxelBench, Display, TEXT("PersistCheck: defaults restored."));
				}
			}
		}
	}
	if (bBenchFeedbackTest && Rows.Num() == 60)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			UGameSettingsSubsystem* Settings = GetWorld()
				? GetWorld()->GetGameInstance()
					? GetWorld()->GetGameInstance()->GetSubsystem<UGameSettingsSubsystem>()
					: nullptr
				: nullptr;
			UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this);
			USubtitleSubsystem* Subtitles = USubtitleSubsystem::Get(this);
			APawn* BenchPawn = GameplayPC->GetPawn();

			FVector FlatPose;
			if (FindFlatWalkPose(FlatPose))
			{
				BenchPoseLocation = FlatPose;
				UE_LOG(LogVoxelBench, Display,
					TEXT("FeedbackTest: flat walk pose at %s."), *FlatPose.ToString());
			}
			ApplyGroundedBenchPose();
			BenchPawn = GameplayPC->GetPawn();

			if (Settings)
			{
				Settings->SetUITextScale(1.30f);
			}
			UE_LOG(LogVoxelBench, Display,
				TEXT("FeedbackTest: app scale=%.2f (target 1.30)."),
				FSlateApplication::IsInitialized()
					? FSlateApplication::Get().GetApplicationScale()
					: 0.0f);

			if (Audio && BenchPawn)
			{
				const FVector At = BenchPawn->GetActorLocation();
				Audio->PlayMobVocal(At, EMobType::RockElemental, false, false);
				Audio->PlaySfx(ELamplighterSfx::AmbienceNight, At, 1.0f);
				Audio->PlaySfx(ELamplighterSfx::BlockBreakStone, At, 1.0f);
				Audio->PlaySfx2D(ELamplighterSfx::UiClick, 1.0f);
				UE_LOG(LogVoxelBench, Display,
					TEXT("FeedbackTest: sfx=%d ambient=%d."),
					Audio->GetSfxCount(), Audio->GetAmbientCount());
			}

			if (Subtitles)
			{
				Subtitles->ShowSubtitle(
					NSLOCTEXT("LamplighterSubtitles", "FeedbackAngelSpeaker", "ANGE"),
					NSLOCTEXT("LamplighterSubtitles", "FeedbackAngelLine", "Un raclement de pierre derrière vous."),
					9.0f,
					FLinearColor(0.91f, 0.64f, 0.24f));
			}
		}
	}
	if (bBenchFeedbackTest && Rows.Num() == 70)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugPlaceBlock();
		}
	}
	if (bBenchFeedbackTest && Rows.Num() == 90)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("feedback-subtitles"), true, false);
	}
	if (bBenchFeedbackTest && Rows.Num() == 110)
	{
		if (UGameSettingsSubsystem* Settings = GetWorld()
			? GetWorld()->GetGameInstance()
				? GetWorld()->GetGameInstance()->GetSubsystem<UGameSettingsSubsystem>()
				: nullptr
			: nullptr)
		{
			Settings->SetUITextScale(1.0f);
			UE_LOG(LogVoxelBench, Display, TEXT("FeedbackTest: app scale restored to 1.00."));
		}
	}
	if (bBenchFeedbackTest && Rows.Num() == 150)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (APawn* BenchPawn = GameplayPC->GetPawn())
			{
				if (const UCharacterMovementComponent* Movement =
					BenchPawn->FindComponentByClass<UCharacterMovementComponent>())
				{
					UE_LOG(LogVoxelBench, Display,
						TEXT("FeedbackTest: pawn speed=%.1f ground=%d falling=%d mode=%d pos=%s."),
						BenchPawn->GetVelocity().Size2D(),
						Movement->IsMovingOnGround() ? 1 : 0,
						Movement->IsFalling() ? 1 : 0,
						static_cast<int32>(Movement->MovementMode),
						*BenchPawn->GetActorLocation().ToString());
				}
			}
		}
	}
	if (bBenchFeedbackTest && Rows.Num() == 140)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("crosshair-target"), true, false);
	}
	if (bBenchFeedbackTest && Rows.Num() == 150)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->SetControlRotation(FRotator(50.0f, 0.0f, 0.0f));
			if (APawn* BenchPawn = GameplayPC->GetPawn())
			{
				if (UCharacterMovementComponent* Movement =
					BenchPawn->FindComponentByClass<UCharacterMovementComponent>())
				{
					Movement->StopMovementImmediately();
					Movement->SetMovementMode(MOVE_None);
				}
			}
			UE_LOG(LogVoxelBench, Display, TEXT("FeedbackTest: looking at the sky for crosshair fade."));
		}
	}
	if (bBenchFeedbackTest && Rows.Num() == 450)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (UReticleWidget* Reticle = GameplayPC->GetReticleWidget())
			{
				UE_LOG(LogVoxelBench, Display,
					TEXT("FeedbackTest: crosshair target=%d opacity=%.2f no-target=%.2f."),
					Reticle->HasTargetForTest() ? 1 : 0,
					Reticle->GetDotOpacityForTest(),
					Reticle->GetNoTargetSecondsForTest());
			}
		}
		FScreenshotRequest::RequestScreenshot(TEXT("crosshair-faded"), true, false);
	}
	if (bBenchFeedbackTest && Rows.Num() == 470)
	{
		if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		{
			UE_LOG(LogVoxelBench, Display,
				TEXT("FeedbackTest: final sfx=%d footsteps=%d ambient=%d ticks=%d."),
				Audio->GetSfxCount(), Audio->GetFootstepCount(), Audio->GetAmbientCount(),
				Audio->GetTickCount());
		}
	}
	if (bBenchMovementTest && Rows.Num() == 60)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				Bindings->SetKey(ELamplighterInputAction::MoveForward, EKeys::W);
				UE_LOG(LogVoxelBench, Display, TEXT("MovementTest: MoveForward rebound to W."));

				if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(
					nullptr, TEXT("/Game/Input/IMC_Default.IMC_Default")))
				{
					for (const FEnhancedActionKeyMapping& Mapping : IMC->GetMappings())
					{
						if (!Mapping.Action || !Mapping.Action->GetName().Contains(TEXT("IA_Move")))
						{
							continue;
						}
						FString Modifiers;
						for (const TObjectPtr<UInputModifier>& Modifier : Mapping.Modifiers)
						{
							Modifiers += Modifier ? Modifier->GetClass()->GetName() : FString(TEXT("None"));
							Modifiers += TEXT("|");
						}
						UE_LOG(LogVoxelBench, Display,
							TEXT("MovementTest: IA_Move key=%s mods=%s."),
							*Mapping.Key.ToString(),
							Modifiers.IsEmpty() ? TEXT("none") : *Modifiers);
					}
				}

				ApplyGroundedBenchPose();
				if (APawn* BenchPawn = GameplayPC->GetPawn())
				{
					// Fly so slope sliding cannot pollute the displacement measurement.
					if (UCharacterMovementComponent* Movement =
						BenchPawn->FindComponentByClass<UCharacterMovementComponent>())
					{
						Movement->StopMovementImmediately();
						Movement->SetMovementMode(MOVE_Flying);
					}
					MovementTestStart = BenchPawn->GetActorLocation();
					UE_LOG(LogVoxelBench, Display,
						TEXT("MovementTest: start=%s mode=flying."),
						*MovementTestStart.ToString());
				}
			}
		}
	}
	if (bBenchMovementTest && Rows.Num() >= 62 && Rows.Num() <= 120 && (Rows.Num() % 2) == 0)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugPressKey(EKeys::W);
		}
	}
	if (bBenchMovementTest && Rows.Num() == 122)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugReleaseKey(EKeys::W);
			if (APawn* BenchPawn = GameplayPC->GetPawn())
			{
				const FVector Delta = BenchPawn->GetActorLocation() - MovementTestStart;
				UE_LOG(LogVoxelBench, Display,
					TEXT("MovementTest: after new W delta=%s |dX|=%.1f (must move)."),
					*Delta.ToString(), FMath::Abs(Delta.X));
			}
		}
	}
	if (bBenchMovementTest && Rows.Num() == 160)
	{
		ApplyGroundedBenchPose();
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (APawn* BenchPawn = GameplayPC->GetPawn())
			{
				if (UCharacterMovementComponent* Movement =
					BenchPawn->FindComponentByClass<UCharacterMovementComponent>())
				{
					Movement->StopMovementImmediately();
					Movement->SetMovementMode(MOVE_Flying);
				}
				MovementTestStart = BenchPawn->GetActorLocation();
				UE_LOG(LogVoxelBench, Display,
					TEXT("MovementTest: old-key start=%s mode=flying."), *MovementTestStart.ToString());
			}
		}
	}
	if (bBenchMovementTest && Rows.Num() >= 200 && Rows.Num() <= 260 && (Rows.Num() % 2) == 0)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugPressKey(EKeys::Z);
		}
	}
	if (bBenchMovementTest && Rows.Num() == 262)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugReleaseKey(EKeys::Z);
			if (APawn* BenchPawn = GameplayPC->GetPawn())
			{
				const FVector Delta = BenchPawn->GetActorLocation() - MovementTestStart;
				UE_LOG(LogVoxelBench, Display,
					TEXT("MovementTest: after old Z delta=%s |dX|=%.1f (must stay still)."),
					*Delta.ToString(), FMath::Abs(Delta.X));
			}
		}
	}
	if (bBenchMovementTest && Rows.Num() == 290)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				Bindings->ResetToDefaults();
				UE_LOG(LogVoxelBench, Display, TEXT("MovementTest: defaults restored."));
			}
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 60)
	{
		AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr);
		AWorldGenerator* BenchGenerator = ResolveGenerator();
		if (GameplayPC && BenchGenerator)
		{
			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				BenchGenerator->OnBlockMiningCompleted.RemoveDynamic(
					this, &UVoxelBenchSubsystem::HandleBenchBlockMined);
				BenchGenerator->OnBlockMiningCompleted.AddDynamic(
					this, &UVoxelBenchSubsystem::HandleBenchBlockMined);
				BenchGenerator->OnCrackStageChanged.RemoveDynamic(
					this, &UVoxelBenchSubsystem::HandleBenchCrackStageChanged);
				BenchGenerator->OnCrackStageChanged.AddDynamic(
					this, &UVoxelBenchSubsystem::HandleBenchCrackStageChanged);

				Bindings->SetKey(ELamplighterInputAction::Jump, EKeys::J);
				Bindings->SetKey(ELamplighterInputAction::Mine, EKeys::K);
				Bindings->SetKey(ELamplighterInputAction::Place, EKeys::V);
				UE_LOG(LogVoxelBench, Display,
					TEXT("EnhancedTest: rebound Jump=J, Mine=K, Place=V."));

				if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(
					nullptr, TEXT("/Game/Input/IMC_Default.IMC_Default")))
				{
					for (const FEnhancedActionKeyMapping& Mapping : IMC->GetMappings())
					{
						const FString ActionName = Mapping.Action
							? Mapping.Action->GetName()
							: FString(TEXT("None"));
						if (ActionName.Contains(TEXT("IA_Jump"))
							|| ActionName.Contains(TEXT("IA_Break"))
							|| ActionName.Contains(TEXT("IA_Interact"))
							|| ActionName.Contains(TEXT("IA_PlaceBlock")))
						{
							UE_LOG(LogVoxelBench, Display,
								TEXT("EnhancedTest: IMC %s -> %s."),
								*ActionName, *Mapping.Key.ToString());
						}
					}
				}

				if (const ACharacter* Character = Cast<ACharacter>(GameplayPC->GetPawn()))
				{
					const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
					UE_LOG(LogVoxelBench, Display,
						TEXT("EnhancedTest: before jump grounded=%d falling=%d z=%.1f."),
						Movement && Movement->IsMovingOnGround() ? 1 : 0,
						Movement && Movement->IsFalling() ? 1 : 0,
						Character->GetVelocity().Z);
				}
			}
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 62)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugPressKey(EKeys::J);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 64)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugReleaseKey(EKeys::J);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 75)
	{
		if (const ACharacter* Character = Cast<ACharacter>(
			GetWorld() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr))
		{
			UE_LOG(LogVoxelBench, Display,
				TEXT("EnhancedTest: after J falling=%d z=%.1f (new jump key must fire)."),
				Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling() ? 1 : 0,
				Character->GetVelocity().Z);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 120)
	{
		ApplyGroundedBenchPose();
		UE_LOG(LogVoxelBench, Display, TEXT("EnhancedTest: reset pose for the old-key test."));
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 140)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			const ACharacter* Character = Cast<ACharacter>(GameplayPC->GetPawn());
			UE_LOG(LogVoxelBench, Display,
				TEXT("EnhancedTest: grounded=%d; pressing old Space."),
				Character && Character->GetCharacterMovement()
					&& Character->GetCharacterMovement()->IsMovingOnGround() ? 1 : 0);
			GameplayPC->DebugPressKey(EKeys::SpaceBar);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 142)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugReleaseKey(EKeys::SpaceBar);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 155)
	{
		if (const ACharacter* Character = Cast<ACharacter>(
			GetWorld() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr))
		{
			UE_LOG(LogVoxelBench, Display,
				TEXT("EnhancedTest: after old Space falling=%d z=%.1f (must stay grounded)."),
				Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling() ? 1 : 0,
				Character->GetVelocity().Z);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 170)
	{
		ApplyGroundedBenchPose();
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			// Aim at the ground in front: -20° lands beyond the 300 uu reach, -60° places
			// under the capsule. -40° lands ~200 uu ahead, inside reach and outside the pawn.
			GameplayPC->SetControlRotation(FRotator(-40.0f, 0.0f, 0.0f));
			if (APawn* BenchPawn = GameplayPC->GetPawn())
			{
				if (UCharacterMovementComponent* Movement =
					BenchPawn->FindComponentByClass<UCharacterMovementComponent>())
				{
					Movement->StopMovementImmediately();
					Movement->SetMovementMode(MOVE_None);
				}
			}
		}
		UE_LOG(LogVoxelBench, Display, TEXT("EnhancedTest: reset pose for the place test."));
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 180)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugPressKey(EKeys::V);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 182)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugReleaseKey(EKeys::V);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 220)
	{
		AWorldGenerator* BenchGenerator = ResolveGenerator();
		if (BenchGenerator)
		{
			int32 PX = 0, PY = 0, PZ = 0;
			BenchGenerator->WorldLocationToVoxelCoord(BenchPoseLocation, PX, PY, PZ);
			int32 Found = 0;
			for (int32 Dz = -4; Dz <= 2; ++Dz)
			{
				for (int32 Dy = -4; Dy <= 4; ++Dy)
				{
					for (int32 Dx = -4; Dx <= 4; ++Dx)
					{
						uint8 BlockID = 0;
						if (BenchGenerator->GetVoxelAt(PX + Dx, PY + Dy, PZ + Dz, BlockID)
							&& BlockID == 15)
						{
							++Found;
						}
					}
				}
			}
			UE_LOG(LogVoxelBench, Display,
				TEXT("EnhancedTest: after V found %d crafting table block(s) (must be >= 1)."), Found);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 165)
	{
		if (AWorldGenerator* BenchGenerator = ResolveGenerator())
		{
			int32 PX = 0, PY = 0, PZ = 0;
			BenchGenerator->WorldLocationToVoxelCoord(BenchPoseLocation, PX, PY, PZ);
			int32 Removed = 0;
			for (int32 Dz = -4; Dz <= 2; ++Dz)
			{
				for (int32 Dy = -4; Dy <= 4; ++Dy)
				{
					for (int32 Dx = -4; Dx <= 4; ++Dx)
					{
						uint8 BlockID = 0;
						if (BenchGenerator->GetVoxelAt(PX + Dx, PY + Dy, PZ + Dz, BlockID)
							&& BlockID == 15)
						{
							uint8 Dropped = 0;
							if (BenchGenerator->BreakBlockAtVoxel(PX + Dx, PY + Dy, PZ + Dz, Dropped))
							{
								++Removed;
							}
						}
					}
				}
			}
			UE_LOG(LogVoxelBench, Display,
				TEXT("EnhancedTest: removed %d pre-existing table block(s) near the pose."), Removed);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 240)
	{
		ApplyGroundedBenchPose();
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			// Aim steeply at the ground so the mining trace hits within the 600 uu reach.
			GameplayPC->SetControlRotation(FRotator(-60.0f, 0.0f, 0.0f));
			// Freeze the pawn so the target block does not drift while the crack progresses.
			if (APawn* BenchPawn = GameplayPC->GetPawn())
			{
				if (UCharacterMovementComponent* Movement =
					BenchPawn->FindComponentByClass<UCharacterMovementComponent>())
				{
					Movement->StopMovementImmediately();
					Movement->SetMovementMode(MOVE_None);
				}
			}
		}
		UE_LOG(LogVoxelBench, Display, TEXT("EnhancedTest: reset pose for the mine test."));
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 245)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			const FIntVector Target = AChunkActor::GetGlobalTargetedBlockVoxel(this, GameplayPC);
			const uint8 TargetID = AChunkActor::GetGlobalTargetedBlockID(this, GameplayPC);
			UE_LOG(LogVoxelBench, Display,
				TEXT("EnhancedTest: targeted voxel=%s block=%d camera=%s rot=%s."),
				*Target.ToString(), TargetID,
				GameplayPC->PlayerCameraManager
					? *GameplayPC->PlayerCameraManager->GetCameraLocation().ToString()
					: TEXT("none"),
				GameplayPC->PlayerCameraManager
					? *GameplayPC->PlayerCameraManager->GetCameraRotation().ToString()
					: TEXT("none"));
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 250)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugPressKey(EKeys::K);
			UE_LOG(LogVoxelBench, Display, TEXT("EnhancedTest: holding new Mine key K."));
		}
	}
	if (bBenchEnhancedInputTest && (Rows.Num() == 300 || Rows.Num() == 500 || Rows.Num() == 700))
	{
		if (AWorldGenerator* BenchGenerator = ResolveGenerator())
		{
			UE_LOG(LogVoxelBench, Display,
				TEXT("EnhancedTest: mining queue=%d active=%d."),
				BenchGenerator->GetMiningQueueCount(),
				BenchGenerator->GetActiveMiningTasks().Num());
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() >= 250 && Rows.Num() <= 800 && (Rows.Num() % 2) == 0)
	{
		// Triggered events need the key to stay actuated; resend the press every other frame
		// so the Enhanced Input break action keeps firing in this headless bench.
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugPressKey(EKeys::K);
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 850)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugReleaseKey(EKeys::K);
			UE_LOG(LogVoxelBench, Display, TEXT("EnhancedTest: released Mine key K."));
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 900)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				Bindings->ResetToDefaults();
				UE_LOG(LogVoxelBench, Display, TEXT("EnhancedTest: defaults restored."));
			}
		}
	}
	if (bBenchEnhancedInputTest && Rows.Num() == 950)
	{
		if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(
			nullptr, TEXT("/Game/Input/IMC_Default.IMC_Default")))
		{
			for (const FEnhancedActionKeyMapping& Mapping : IMC->GetMappings())
			{
				const FString ActionName = Mapping.Action
					? Mapping.Action->GetName()
					: FString(TEXT("None"));
				if (ActionName.Contains(TEXT("IA_Jump"))
					|| ActionName.Contains(TEXT("IA_Break"))
					|| ActionName.Contains(TEXT("IA_Interact"))
					|| ActionName.Contains(TEXT("IA_PlaceBlock")))
				{
					UE_LOG(LogVoxelBench, Display,
						TEXT("EnhancedTest: restored IMC %s -> %s."),
						*ActionName, *Mapping.Key.ToString());
				}
			}
		}
	}
	if ((bBenchEnhancedPersistSet || bBenchEnhancedPersistCheck) && Rows.Num() == 60)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				if (bBenchEnhancedPersistSet)
				{
					Bindings->SetKey(ELamplighterInputAction::Jump, EKeys::J);
					UE_LOG(LogVoxelBench, Display,
						TEXT("EnhancedPersistSet: Jump=J written to GameUserSettings.ini."));
				}
				else
				{
					UE_LOG(LogVoxelBench, Display,
						TEXT("EnhancedPersistCheck: loaded Jump=%s (expected J)."),
						*Bindings->GetKey(ELamplighterInputAction::Jump).ToString());
					if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(
						nullptr, TEXT("/Game/Input/IMC_Default.IMC_Default")))
					{
						for (const FEnhancedActionKeyMapping& Mapping : IMC->GetMappings())
						{
							if (Mapping.Action && Mapping.Action->GetName().Contains(TEXT("IA_Jump")))
							{
								UE_LOG(LogVoxelBench, Display,
									TEXT("EnhancedPersistCheck: IMC IA_Jump -> %s."),
									*Mapping.Key.ToString());
							}
						}
					}
					Bindings->ResetToDefaults();
					UE_LOG(LogVoxelBench, Display,
						TEXT("EnhancedPersistCheck: defaults restored."));
				}
			}
		}
	}
	if ((bBenchMovePersistSet || bBenchMovePersistCheck) && Rows.Num() == 60)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				if (bBenchMovePersistSet)
				{
					Bindings->SetKey(ELamplighterInputAction::MoveForward, EKeys::W);
					UE_LOG(LogVoxelBench, Display,
						TEXT("MovePersistSet: MoveForward=W written to GameUserSettings.ini."));
				}
				else
				{
					UE_LOG(LogVoxelBench, Display,
						TEXT("MovePersistCheck: loaded MoveForward=%s (expected W)."),
						*Bindings->GetKey(ELamplighterInputAction::MoveForward).ToString());
					if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(
						nullptr, TEXT("/Game/Input/IMC_Default.IMC_Default")))
					{
						for (const FEnhancedActionKeyMapping& Mapping : IMC->GetMappings())
						{
							if (!Mapping.Action || !Mapping.Action->GetName().Contains(TEXT("IA_Move")))
							{
								continue;
							}
							FString Modifiers;
							for (const TObjectPtr<UInputModifier>& Modifier : Mapping.Modifiers)
							{
								Modifiers += Modifier ? Modifier->GetClass()->GetName() : FString(TEXT("None"));
								Modifiers += TEXT("|");
							}
							UE_LOG(LogVoxelBench, Display,
								TEXT("MovePersistCheck: IA_Move key=%s mods=%s."),
								*Mapping.Key.ToString(),
								Modifiers.IsEmpty() ? TEXT("none") : *Modifiers);
						}
					}
					Bindings->ResetToDefaults();
					UE_LOG(LogVoxelBench, Display,
						TEXT("MovePersistCheck: defaults restored."));
				}
			}
		}
	}
	if (bBenchControlsShot && Rows.Num() == 90)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			GameplayPC->DebugSettingsControls();
		}
	}
	if (bBenchControlsShot && Rows.Num() == 150)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("settings-controls"), true, false);
	}
	if (bBenchControlsShot && Rows.Num() == 190)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			// Capture Inventory: its position depends on the action ordering.
			const TArray<ELamplighterInputAction> Actions = UInputBindingSubsystem::GetAllActions();
			GameplayPC->DebugSettingsControls(
				Actions.IndexOfByKey(ELamplighterInputAction::Inventory));
		}
	}
	if (bBenchControlsShot && Rows.Num() == 250)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("settings-controls-rebind"), true, false);
	}
	if (bBenchControlsShot && Rows.Num() == 270)
	{
		// Route a real Slate key press along the focus path: this exercises the capture
		// UI, not just the binding subsystem.
		FSlateApplication::Get().ProcessKeyDownEvent(
			FKeyEvent(EKeys::K, FModifierKeysState(), 0, false, 0, 0));

		AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr);
		if (UInputBindingSubsystem* Bindings = GameplayPC
			? LamplighterInputBindings::Get(GameplayPC)
			: nullptr)
		{
			FString Stored;
			GConfig->GetString(
				TEXT("Lamplighter.Input"),
				TEXT("Inventory"),
				Stored,
				GGameUserSettingsIni);
			UE_LOG(LogVoxelBench, Display,
				TEXT("ControlsShot: Slate key K -> Inventory is now %s, ini='%s'."),
				*Bindings->GetKey(ELamplighterInputAction::Inventory).ToString(),
				*Stored);
		}
	}
	if (bBenchControlsShot && Rows.Num() == 310)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("settings-controls-rebound"), true, false);
	}
	if (bBenchControlsShot && Rows.Num() == 330)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (UInputBindingSubsystem* Bindings = LamplighterInputBindings::Get(GameplayPC))
			{
				Bindings->ResetToDefaults();
			}
		}
		UE_LOG(LogVoxelBench, Display, TEXT("ControlsShot: default bindings restored."));
	}
	if (bBenchLowHpShot && Rows.Num() == 80)
	{
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			if (APawn* Pawn = PC->GetPawn())
			{
				if (UPlayerVitalSystem* Vitals = Pawn->FindComponentByClass<UPlayerVitalSystem>())
				{
					Vitals->DebugSetHealthPercent(0.15f);
					Vitals->DebugSetSprintMeterPercent(0.05f);
					UE_LOG(LogVoxelBench, Display,
						TEXT("LowHpShot: HP %.1f/%.1f (%.0f%%), sprint %.0f%%, breath=%d."),
						Vitals->CurrentHealth, Vitals->MaxHealth,
						100.0f * Vitals->GetHealthPercent(),
						100.0f * Vitals->GetSprintMeterPercent(),
						Vitals->IsLowStaminaBreathActive() ? 1 : 0);
				}
			}
		}
	}
	if (bBenchLowHpShot && Rows.Num() == 140)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("low-health-blood"), true, false);
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			if (APawn* Pawn = PC->GetPawn())
			{
				if (UPlayerVitalSystem* Vitals = Pawn->FindComponentByClass<UPlayerVitalSystem>())
				{
					UE_LOG(LogVoxelBench, Display,
						TEXT("LowHpShot: capture at HP %.1f/%.1f, breath active=%d."),
						Vitals->CurrentHealth, Vitals->MaxHealth,
						Vitals->IsLowStaminaBreathActive() ? 1 : 0);
				}
			}
		}
	}
	if (bBenchLowHpShot && Rows.Num() == 200)
	{
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			if (APawn* Pawn = PC->GetPawn())
			{
				if (UPlayerVitalSystem* Vitals = Pawn->FindComponentByClass<UPlayerVitalSystem>())
				{
					Vitals->DebugSetHealthPercent(1.0f);
					Vitals->DebugSetSprintMeterPercent(1.0f);
					UE_LOG(LogVoxelBench, Display, TEXT("LowHpShot: restored full HP/stamina."));
				}
			}
		}
	}

	if (bBenchEcologyAudit && Rows.Num() == 60)
	{
		AWorldGenerator* AuditGenerator = ResolveGenerator();
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		UMobSpawnerSystem* Spawner = AuditGenerator ? AuditGenerator->FindComponentByClass<UMobSpawnerSystem>() : nullptr;
		UDayNightCycleSystem* DayNight = AuditGenerator ? AuditGenerator->FindComponentByClass<UDayNightCycleSystem>() : nullptr;
		if (Spawner && Pawn)
		{
			if (DayNight)
			{
				DayNight->SetTimeOfDay(0.25f);
			}
			UE_LOG(LogVoxelBench, Display,
				TEXT("EcologyAudit: caps=%d local=%d distance=%.0f..%.0f despawn=%.0f interval=%.1f nightOnlyEye=%d."),
				Spawner->MaxMobCap,
				Spawner->CategorySettings.Num() > 0 ? Spawner->CategorySettings[0].LocalCap : -1,
				Spawner->MinSpawnDistance, Spawner->MaxSpawnDistance,
				Spawner->DespawnDistance, Spawner->SpawnInterval,
				LamplighterMobRules::IsNightOnlySpawn(EMobType::EyeElemental) ? 1 : 0);

			if (Spawner->CategorySettings.Num() > 0)
			{
				const TArray<FMobSpawnWeight> DayWeights = UMobSpawnerSystem::BuildAllowedTypeWeights(
					Spawner->CategorySettings[0].TypeWeights, false);
				const TArray<FMobSpawnWeight> NightWeights = UMobSpawnerSystem::BuildAllowedTypeWeights(
					Spawner->CategorySettings[0].TypeWeights, true);
				UE_LOG(LogVoxelBench, Display,
					TEXT("EcologyAudit: spawn table day=%d types night=%d types (eye day=%d night=%d)."),
					DayWeights.Num(), NightWeights.Num(),
					LamplighterMobRules::IsSpawnAllowed(EMobType::EyeElemental, false) ? 1 : 0,
					LamplighterMobRules::IsSpawnAllowed(EMobType::EyeElemental, true) ? 1 : 0);
			}

			const FVector Origin = Pawn->GetActorLocation();
			const struct { EMobType Type; FVector Offset; const TCHAR* Name; } Entries[] = {
				{EMobType::RockElemental, FVector(900.0f, 0.0f, 0.0f), TEXT("Rock")},
				{EMobType::Spider, FVector(0.0f, 900.0f, 0.0f), TEXT("Spider")},
				{EMobType::EyeElemental, FVector(450.0f, 0.0f, 0.0f), TEXT("Eye")},
				{EMobType::Creeper, FVector(0.0f, -900.0f, 0.0f), TEXT("Creeper")}
			};
			for (const auto& Entry : Entries)
			{
				AMobCharacter* Mob = nullptr;
				if (Entry.Type == EMobType::EyeElemental)
				{
					const TSubclassOf<AMobCharacter> EyeClass =
						Spawner->MobClasses.FindRef(EMobType::EyeElemental);
					if (EyeClass)
					{
						Mob = Spawner->SpawnMob(EyeClass, Origin + Entry.Offset);
					}
				}
				if (!Mob)
				{
					Mob = Spawner->SpawnMobByType(Entry.Type, Origin + Entry.Offset);
				}
				if (Mob)
				{
					EcologyAuditMobs.Add(Mob);
					UE_LOG(LogVoxelBench, Display,
						TEXT("EcologyAudit: %s HP=%.1f speed=%.0f damage=%.1f dist=%.0f dayAggro=%d."),
						Entry.Name, Mob->MobDefinition.MaxHealth, Mob->MobDefinition.MoveSpeed,
						Mob->MobDefinition.AttackDamage,
						FVector::Dist(Origin, Mob->GetActorLocation()),
						Mob->IsAggressionAllowed() ? 1 : 0);
				}
			}

			if (DayNight)
			{
				DayNight->SetTimeOfDay(0.75f);
			}
			for (const TWeakObjectPtr<AMobCharacter>& MobPtr : EcologyAuditMobs)
			{
				if (const AMobCharacter* Mob = MobPtr.Get())
				{
					UE_LOG(LogVoxelBench, Display,
						TEXT("EcologyAudit: night %s aggro=%d night=%d."),
						*StaticEnum<EMobType>()->GetDisplayNameTextByValue(
							static_cast<int64>(Mob->MobType)).ToString(),
						Mob->IsAggressionAllowed() ? 1 : 0,
						DayNight && DayNight->IsNight() ? 1 : 0);
				}
			}

			// Force the walking mobs to chase so the next sample measures their real
			// velocity after nightfall, not just the definition speed.
			if (Pawn)
			{
				for (const TWeakObjectPtr<AMobCharacter>& MobPtr : EcologyAuditMobs)
				{
					if (AMobCharacter* Mob = MobPtr.Get())
					{
						if (Mob->MobType != EMobType::EyeElemental && Mob->IsAggressionAllowed())
						{
							Mob->ChaseTarget(Pawn);
						}
					}
				}
			}
		}
	}

	if (bBenchEcologyAudit && Rows.Num() == 200)
	{
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (Pawn)
		{
			if (const UPlayerVitalSystem* Vitals = Pawn->FindComponentByClass<UPlayerVitalSystem>())
			{
				const UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>();
				int32 ActiveMobs = -1;
				if (AWorldGenerator* AuditGenerator = ResolveGenerator())
				{
					if (const UMobSpawnerSystem* Spawner = AuditGenerator->FindComponentByClass<UMobSpawnerSystem>())
					{
						ActiveMobs = Spawner->GetActiveMobCount();
					}
				}
				UE_LOG(LogVoxelBench, Display,
					TEXT("EcologyAudit: player HP=%.1f/%.1f stamina=%.0f%% movement=%d maxWalk=%.0f activeMobs=%d."),
					Vitals->CurrentHealth, Vitals->MaxHealth,
					100.0f * Vitals->GetStaminaPercent(),
					Movement ? static_cast<int32>(Movement->MovementMode) : -1,
					Movement ? Movement->MaxWalkSpeed : -1.0f,
					ActiveMobs);
			}
		}
		for (const TWeakObjectPtr<AMobCharacter>& MobPtr : EcologyAuditMobs)
		{
			if (const AMobCharacter* Mob = MobPtr.Get())
			{
				const UCharacterMovementComponent* MobMove =
					Mob->FindComponentByClass<UCharacterMovementComponent>();
				UE_LOG(LogVoxelBench, Display,
					TEXT("EcologyAudit: %s speedNow=%.0f maxWalk=%.0f distNow=%.0f aggro=%d hp=%.1f."),
					*StaticEnum<EMobType>()->GetDisplayNameTextByValue(
						static_cast<int64>(Mob->MobType)).ToString(),
					Mob->GetVelocity().Size2D(),
					MobMove ? MobMove->MaxWalkSpeed : -1.0f,
					Pawn ? FVector::Dist(Pawn->GetActorLocation(), Mob->GetActorLocation()) : -1.0f,
					Mob->IsAggressionAllowed() ? 1 : 0,
					Mob->CurrentHealth);
			}
		}
		FScreenshotRequest::RequestScreenshot(TEXT("ecology-audit"), true, false);
	}

	if (bBenchEcologyAudit && Rows.Num() == 320)
	{
		for (const TWeakObjectPtr<AMobCharacter>& MobPtr : EcologyAuditMobs)
		{
			if (AMobCharacter* Mob = MobPtr.Get())
			{
				Mob->Destroy();
			}
		}
		EcologyAuditMobs.Reset();
		if (AWorldGenerator* CleanupGenerator = ResolveGenerator())
		{
			if (UDayNightCycleSystem* CleanupDayNight = CleanupGenerator->FindComponentByClass<UDayNightCycleSystem>())
			{
				CleanupDayNight->SetTimeOfDay(0.25f);
			}
		}
		UE_LOG(LogVoxelBench, Display, TEXT("EcologyAudit: cleanup complete."));
	}

	if (bBenchCombatTest && Rows.Num() == 60)
	{
		AWorldGenerator* CombatGenerator = ResolveGenerator();
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		UMobSpawnerSystem* Spawner = CombatGenerator
			? CombatGenerator->FindComponentByClass<UMobSpawnerSystem>() : nullptr;
		UDayNightCycleSystem* DayNight = CombatGenerator
			? CombatGenerator->FindComponentByClass<UDayNightCycleSystem>() : nullptr;
		if (Spawner && Pawn)
		{
			if (DayNight)
			{
				DayNight->SetTimeOfDay(0.75f);
			}
			if (UPlayerVitalSystem* Vitals = Pawn->FindComponentByClass<UPlayerVitalSystem>())
			{
				Vitals->DebugSetHealthPercent(1.0f);
			}
			const FVector Spawn = Pawn->GetActorLocation()
				+ Pawn->GetActorForwardVector() * 150.0f;
			CombatMob = Spawner->SpawnMobByType(EMobType::RockElemental, Spawn);
			if (AMobCharacter* Mob = CombatMob.Get())
			{
				Mob->ChaseTarget(Pawn);
				UE_LOG(LogVoxelBench, Display,
					TEXT("CombatTest: Rock HP=%.1f damage=%.1f attackRange=%.0f dist=%.0f."),
					Mob->MobDefinition.MaxHealth, Mob->MobDefinition.AttackDamage,
					Mob->MobDefinition.AttackRange,
					FVector::Dist(Pawn->GetActorLocation(), Mob->GetActorLocation()));
			}
		}
	}

	if (bBenchCombatTest && (Rows.Num() == 100 || Rows.Num() == 300
		|| Rows.Num() == 500 || Rows.Num() == 700))
	{
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (AMobCharacter* Mob = CombatMob.Get())
		{
			if (Pawn)
			{
				Mob->PerformAttack(Pawn);
			}
			if (UPlayerVitalSystem* Vitals = Pawn ? Pawn->FindComponentByClass<UPlayerVitalSystem>() : nullptr)
			{
				UE_LOG(LogVoxelBench, Display,
					TEXT("CombatTest: hit at row %d -> HP %.1f/%.1f alive=%d."),
					Rows.Num(), Vitals->CurrentHealth, Vitals->MaxHealth,
					Vitals->bIsAlive ? 1 : 0);
			}
		}
	}

	if (bBenchCombatTest && Rows.Num() == 600)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("combat-test"), true, false);
	}

	if (bBenchCombatTest && Rows.Num() == 820)
	{
		if (AMobCharacter* Mob = CombatMob.Get())
		{
			Mob->Destroy();
		}
		CombatMob.Reset();
		if (AWorldGenerator* CombatGenerator = ResolveGenerator())
		{
			if (UDayNightCycleSystem* DayNight = CombatGenerator->FindComponentByClass<UDayNightCycleSystem>())
			{
				DayNight->SetTimeOfDay(0.25f);
			}
		}
		UE_LOG(LogVoxelBench, Display, TEXT("CombatTest: cleanup complete."));
	}
	if (bBenchHudShot && Rows.Num() == 120)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("hud-items"), true, false);
	}
	if (bBenchDumpHud && Rows.Num() == 100)
	{
		for (TObjectIterator<UUserWidget> It; It; ++It)
		{
			UUserWidget* Widget = *It;
			if (!Widget || !Widget->IsInViewport() || Widget->GetWorld() != GetWorld())
			{
				continue;
			}
			const FString ClassName = Widget->GetClass()->GetName();
			UE_LOG(LogVoxelBench, Display, TEXT("HUDROOT %s"), *ClassName);
			if (!ClassName.Contains(TEXT("WB_HUD"))
				&& !ClassName.Contains(TEXT("WB_QuickSlots"))
				&& !ClassName.Contains(TEXT("UI_Horror")))
			{
				continue;
			}

			UE_LOG(LogVoxelBench, Display, TEXT("HUDTREE %s"), *ClassName);
			if (Widget->WidgetTree)
			{
				Widget->WidgetTree->ForEachWidgetAndDescendants([](UWidget* Child)
				{
					if (Child)
					{
						UE_LOG(LogVoxelBench, Display,
							TEXT("  HUDWIDGET %s :: %s :: visible=%d"),
							*Child->GetName(), *Child->GetClass()->GetName(),
							Child->IsVisible() ? 1 : 0);
					}
				});
			}
		}
	}

	if (bBenchIconGallery && Rows.Num() == 200)
	{
		UE_LOG(LogVoxelBench, Display, TEXT("IconGallery: requesting screenshot at row 200."));
		FScreenshotRequest::RequestScreenshot(TEXT("icon-gallery"), true, false);
	}
	if ((bBenchIconGallery || bBenchIconGalleryBlocks) && Rows.Num() == 150)
	{
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
		{
			if (UQuickSlotsWidget* HUD = GameplayPC->GetQuickSlotsWidget())
			{
				UQuickSlotsInventorySystem::SetSelectedQuickSlotIndex(HUD, 2);
				UE_LOG(LogVoxelBench, Display, TEXT("IconGallery: native HUD selection set to slot 3."));
			}
		}
	}
	if ((bBenchIconGallery || bBenchIconGalleryBlocks) && Rows.Num() == 220)
	{
		if (AGameplayPlayerController* GameplayPC =
			Cast<AGameplayPlayerController>(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
		{
			if (GameplayPC->IsAnyPanelOpen())
			{
				GameplayPC->ToggleInventory();
			}
		}
	}
	if ((bBenchIconGallery || bBenchIconGalleryBlocks) && Rows.Num() == 300)
	{
		FScreenshotRequest::RequestScreenshot(
			bBenchIconGalleryBlocks ? TEXT("icon-gallery-blocks-hud") : TEXT("icon-gallery-hud"),
			true, false);
	}
	if (bBenchIconGalleryBlocks && Rows.Num() == 200)
	{
		UE_LOG(LogVoxelBench, Display, TEXT("IconGalleryBlocks: requesting screenshot at row 200."));
		FScreenshotRequest::RequestScreenshot(TEXT("icon-gallery-blocks"), true, false);
	}
	if (bBenchCraftTest && Rows.Num() == 200)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("crafting-panel"), true, false);
	}
	if (bBenchCraftTest && Rows.Num() == 220)
	{
		if (UCraftingWidget* Crafting = BenchCraftingWidget.Get())
		{
			Crafting->CraftCurrentRecipe();
		}
	}
	if (bBenchCraftTest && Rows.Num() == 240)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("crafting-result"), true, false);
	}
	if (bBenchCraftDrag && Rows.Num() == 100)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("craft-drag-before"), true, false);
	}
	if (bBenchCraftDrag && Rows.Num() == 380)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("craft-drag-mid"), true, false);
	}
	if (bBenchCraftDrag && Rows.Num() == 720)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("craft-drag-after"), true, false);
	}
	if (bBenchCraftSplit && Rows.Num() == 100)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("craft-split-before"), true, false);
	}
	if (bBenchCraftSplit && Rows.Num() == 500)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("craft-split-after"), true, false);
	}
	if (bBenchInventoryDrag && Rows.Num() == 100)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("inventory-drag-before"), true, false);
	}
	if (bBenchInventoryDrag && Rows.Num() == 520)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("inventory-drag-after"), true, false);
	}
	if (bBenchInventoryCraft && Rows.Num() == 100)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("inventory-craft-before"), true, false);
	}
	if (bBenchInventoryCraft && Rows.Num() == 400)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("inventory-craft-grid"), true, false);
	}
	if (bBenchInventoryCraft && Rows.Num() == 560)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("inventory-craft-after"), true, false);
	}
	if (bBenchRecipeBook && Rows.Num() == 100)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("recipe-book-before"), true, false);
	}
	if (bBenchRecipeBook && Rows.Num() == 350)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("recipe-book-filled"), true, false);
	}
	if (bBenchRecipeBook && Rows.Num() == 560)
	{
		FScreenshotRequest::RequestScreenshot(TEXT("recipe-book-crafted"), true, false);
	}
	if (bBenchPlaceTable)
	{
		AWorldGenerator* BenchGenerator = ResolveGenerator();
		APlayerController* BenchPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		APawn* BenchPawn = BenchPC ? BenchPC->GetPawn() : nullptr;
		AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(BenchPC);
		if (Rows.Num() == 120 && GameplayPC)
		{
			GameplayPC->DebugPlaceBlock();
		}
		if (Rows.Num() == 140 && BenchGenerator && BenchPawn)
		{
			int32 PX = 0, PY = 0, PZ = 0;
			BenchGenerator->WorldLocationToVoxelCoord(BenchPawn->GetActorLocation(), PX, PY, PZ);
			int32 Found = 0;
			for (int32 Dz = -4; Dz <= 2; ++Dz)
			{
				for (int32 Dy = -4; Dy <= 4; ++Dy)
				{
					for (int32 Dx = -4; Dx <= 4; ++Dx)
					{
						uint8 BlockID = 0;
						if (BenchGenerator->GetVoxelAt(PX + Dx, PY + Dy, PZ + Dz, BlockID)
							&& BlockID == 15)
						{
							++Found;
						}
					}
				}
			}
			UE_LOG(LogVoxelBench, Display, TEXT("PlaceTable: found %d crafting table block(s) near the pawn."), Found);
		}
		if (Rows.Num() == 160 && BenchGenerator)
		{
			const bool bInteracted = BenchGenerator->InteractWithTargetBlock();
			UE_LOG(LogVoxelBench, Display, TEXT("PlaceTable: interact returned %d."), bInteracted ? 1 : 0);
		}
		if (Rows.Num() == 100)
		{
			FScreenshotRequest::RequestScreenshot(TEXT("place-table-before"), true, false);
		}
		if (Rows.Num() == 200)
		{
			FScreenshotRequest::RequestScreenshot(TEXT("place-table-after"), true, false);
		}
		if (Rows.Num() == 400)
		{
			FScreenshotRequest::RequestScreenshot(TEXT("place-table-panel"), true, false);
		}
	}

	if (NoUIAtFrame > 0 && Rows.Num() == NoUIAtFrame)
	{
		if (UWorld* World = GetWorld())
		{
			TArray<UUserWidget*> Widgets;
			for (TObjectIterator<UUserWidget> It; It; ++It)
			{
				if (It->GetWorld() == World)
				{
					Widgets.Add(*It);
				}
			}
			for (UUserWidget* Widget : Widgets)
			{
				Widget->RemoveFromParent();
			}
		}
		AddMarker(TEXT("NoUI"));
	}

	AppendRow(*Generator, DeltaTime, nullptr);

	const bool bSecondsElapsed = AutoStopAfterSeconds > 0.0f
		&& FPlatformTime::Seconds() - StartSeconds >= AutoStopAfterSeconds;
	if ((AutoStopAfterFrames > 0 && Rows.Num() >= AutoStopAfterFrames) || bSecondsElapsed)
	{
		StopRecording();
		if (bQuitWhenDone)
		{
			UE_LOG(LogVoxelBench, Display, TEXT("Voxel benchmark complete; requesting exit."));
			FPlatformMisc::RequestExit(false);
		}
	}
}

void UVoxelBenchSubsystem::AppendRow(const AWorldGenerator& Generator, float DeltaTime, const TCHAR* Marker)
{
	const FVoxelFrameStats& Stats = Generator.GetLastFrameStats();

	FVector PlayerLocation = FVector::ZeroVector;
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* Pawn = PC->GetPawn())
			{
				PlayerLocation = Pawn->GetActorLocation();
			}
		}
	}

	const float DeltaMs = DeltaTime * 1000.0f;
	const float GameThreadMs = FPlatformTime::ToMilliseconds(GGameThreadTime);
	const float RenderThreadMs = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	const float GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	const float RhiThreadMs = FPlatformTime::ToMilliseconds(GRHIThreadTime);
	const int32 DrawCalls = GNumDrawCallsRHI[0];
	const int32 Primitives = GNumPrimitivesDrawnRHI[0];

	float PresentedFpsValue = 0.0f;
	int32 FramesPresented = 0;
	UGameSettingsSubsystem::GetFrameGenerationTiming(PresentedFpsValue, FramesPresented);
	if (PresentedFpsValue > 0.0f)
	{
		PresentedFps.Add(PresentedFpsValue);
	}

	FrameTimesMs.Add(DeltaMs);
	GameThreadTimesMs.Add(GameThreadMs);
	RenderThreadTimesMs.Add(RenderThreadMs);
	GpuTimesMs.Add(GpuMs);

	Rows.Add(FString::Printf(
		TEXT("%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%.1f,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.1f,%.1f,%.1f,%d,%d,%s"),
		Rows.Num() + 1,
		FPlatformTime::Seconds() - StartSeconds,
		DeltaMs,
		GameThreadMs,
		RenderThreadMs,
		GpuMs,
		RhiThreadMs,
		DrawCalls,
		Primitives,
		PresentedFpsValue,
		FramesPresented,
		Generator.GetActiveChunkCount(),
		Generator.GetPendingGenerationCount(),
		Generator.GetPendingRemeshCount(),
		Stats.ChunksGenerated,
		Stats.ChunksRemeshed,
		Stats.StreamingMs,
		Stats.GenerationMs,
		Stats.MeshMs,
		Stats.RemeshMs,
		PlayerLocation.X,
		PlayerLocation.Y,
		PlayerLocation.Z,
		Generator.GetRenderDistance(),
		Generator.GetFastLeaves() ? 1 : 0,
		Marker ? Marker : TEXT("")));

	if (Rows.Num() % 50 == 0)
	{
		UE_LOG(LogVoxelBench, Display,
			TEXT("Bench progress: rows=%d recording=%d setup=%d iconGallery=%d."),
			Rows.Num(), bRecording ? 1 : 0, bBenchSetupApplied ? 1 : 0, bBenchIconGallery ? 1 : 0);
	}
}

bool UVoxelBenchSubsystem::StartRecording(const FString& Label)
{
	if (bRecording)
	{
		UE_LOG(LogVoxelBench, Warning,
			TEXT("Voxel benchmark is already recording; call mdw.Bench.Stop before starting a new run."));
		return false;
	}

	Rows.Reset();
	FrameTimesMs.Reset();
	GameThreadTimesMs.Reset();
	RenderThreadTimesMs.Reset();
	GpuTimesMs.Reset();
	PresentedFps.Reset();
	StartSeconds = FPlatformTime::Seconds();
	LastOutputPath = MakeDefaultOutputPath(Label);
	bRecording = true;

	UE_LOG(LogVoxelBench, Display, TEXT("Voxel benchmark started. CSV will be written to %s"), *LastOutputPath);
	return true;
}

bool UVoxelBenchSubsystem::StopRecording()
{
	if (!bRecording)
	{
		UE_LOG(LogVoxelBench, Warning, TEXT("Voxel benchmark is not recording."));
		return false;
	}

	bRecording = false;
	FlushToDisk();
	return true;
}

void UVoxelBenchSubsystem::AddMarker(const FString& Marker)
{
	if (!bRecording)
	{
		return;
	}

	if (AWorldGenerator* Generator = ResolveGenerator())
	{
		AppendRow(*Generator, 0.0f, *SanitizeCell(Marker));
	}
}

void UVoxelBenchSubsystem::FlushToDisk()
{
	if (Rows.Num() == 0 || FrameTimesMs.Num() == 0)
	{
		UE_LOG(LogVoxelBench, Warning, TEXT("Voxel benchmark produced no samples; nothing written."));
		return;
	}

	const FString Header = TEXT(
		"Sample,TimeSec,FrameMs,GameThreadMs,RenderThreadMs,GpuMs,RhiThreadMs,DrawCalls,Primitives,"
		"PresentedFPS,FramesPresented,"
		"ActiveChunks,PendingGen,PendingRemesh,"
		"ChunksGenerated,ChunksRemeshed,StreamingMs,GenerationMs,MeshMs,RemeshMs,"
		"PlayerX,PlayerY,PlayerZ,RenderDistance,FastLeaves,Marker\n");

	const FString Contents = Header + FString::Join(Rows, TEXT("\n")) + TEXT("\n");

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(LastOutputPath), /*Tree=*/true);
	if (!FFileHelper::SaveStringToFile(Contents, *LastOutputPath))
	{
		UE_LOG(LogVoxelBench, Error, TEXT("Could not write the voxel benchmark CSV to %s"), *LastOutputPath);
		return;
	}

	TArray<float> Sorted = FrameTimesMs;
	Sorted.Sort();

	double SumMs = 0.0;
	int32 OverBudget = 0;
	int32 OverDoubleBudget = 0;
	for (const float SampleMs : FrameTimesMs)
	{
		SumMs += SampleMs;
		if (SampleMs > FrameBudgetMs)
		{
			++OverBudget;
		}
		if (SampleMs > FrameBudgetMs * 2.0f)
		{
			++OverDoubleBudget;
		}
	}

	const auto PercentileMs = [&Sorted](float P)
	{
		const int32 LastIndex = Sorted.Num() - 1;
		const int32 Index = FMath::Clamp(FMath::FloorToInt(P * LastIndex), 0, LastIndex);
		return Sorted[Index];
	};

	const auto PercentileOf = [](const TArray<float>& Values, float P)
	{
		if (Values.Num() == 0)
		{
			return 0.0f;
		}
		TArray<float> Copy = Values;
		Copy.Sort();
		const int32 LastIndex = Copy.Num() - 1;
		const int32 Index = FMath::Clamp(FMath::FloorToInt(P * LastIndex), 0, LastIndex);
		return Copy[Index];
	};

	const double DurationSeconds = FPlatformTime::Seconds() - StartSeconds;
	const double AverageMs = SumMs / static_cast<double>(FrameTimesMs.Num());

	UE_LOG(LogVoxelBench, Display,
		TEXT("Voxel benchmark: %d frames in %.1f s | avg %.2f ms | p50 %.2f | p95 %.2f | p99 %.2f | max %.2f | "
			 "over %.1f ms: %d (%.1f%%), over %.1f ms: %d (%.1f%%) | CSV: %s"),
		FrameTimesMs.Num(),
		DurationSeconds,
		AverageMs,
		PercentileMs(0.50f),
		PercentileMs(0.95f),
		PercentileMs(0.99f),
		Sorted.Last(),
		FrameBudgetMs,
		OverBudget,
		100.0 * static_cast<double>(OverBudget) / static_cast<double>(FrameTimesMs.Num()),
		FrameBudgetMs * 2.0f,
		OverDoubleBudget,
		100.0 * static_cast<double>(OverDoubleBudget) / static_cast<double>(FrameTimesMs.Num()),
		*LastOutputPath);

	UE_LOG(LogVoxelBench, Display,
		TEXT("Voxel benchmark engine times: GT p50 %.2f p95 %.2f | RT p50 %.2f p95 %.2f | GPU p50 %.2f p95 %.2f"),
		PercentileOf(GameThreadTimesMs, 0.50f),
		PercentileOf(GameThreadTimesMs, 0.95f),
		PercentileOf(RenderThreadTimesMs, 0.50f),
		PercentileOf(RenderThreadTimesMs, 0.95f),
		PercentileOf(GpuTimesMs, 0.50f),
		PercentileOf(GpuTimesMs, 0.95f));

	if (PresentedFps.Num() > 0)
	{
		UE_LOG(LogVoxelBench, Display,
			TEXT("Voxel benchmark presented FPS (frame generation included): p50 %.1f p95 %.1f"),
			PercentileOf(PresentedFps, 0.50f),
			PercentileOf(PresentedFps, 0.95f));
	}

	Rows.Reset();
	FrameTimesMs.Reset();
	GameThreadTimesMs.Reset();
	RenderThreadTimesMs.Reset();
	GpuTimesMs.Reset();
	PresentedFps.Reset();
}

void UVoxelBenchSubsystem::HandleBenchBlockMined(const FIntVector& VoxelCoord, uint8 BlockID)
{
	UE_LOG(LogVoxelBench, Display,
		TEXT("EnhancedTest: mined block %d at %d,%d,%d."),
		BlockID, VoxelCoord.X, VoxelCoord.Y, VoxelCoord.Z);
}

void UVoxelBenchSubsystem::HandleBenchCrackStageChanged(FIntVector VoxelCoord, int32 Stage)
{
	UE_LOG(LogVoxelBench, Display,
		TEXT("EnhancedTest: crack stage %d at %d,%d,%d."),
		Stage, VoxelCoord.X, VoxelCoord.Y, VoxelCoord.Z);
}

FString UVoxelBenchSubsystem::MakeDefaultOutputPath(const FString& Label)
{	const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"));

	// Keep the file name portable: no separators, spaces or reserved characters.
	FString CleanLabel;
	for (const TCHAR Char : Label)
	{
		CleanLabel.AppendChar(FChar::IsAlnum(Char) ? Char : TEXT('_'));
	}
	if (CleanLabel.IsEmpty())
	{
		CleanLabel = TEXT("run");
	}

	return FPaths::Combine(
		FPaths::ProjectSavedDir(),
		TEXT("Profiling"),
		FString::Printf(TEXT("VoxelBench-%s-%s.csv"), *CleanLabel, *Stamp));
}
