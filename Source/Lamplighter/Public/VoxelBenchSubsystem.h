#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VoxelBenchSubsystem.generated.h"

class AWorldGenerator;
class AMobCharacter;
class UCraftingWidget;

/**
 * Per-frame recorder for the voxel streaming benchmark.
 *
 * It samples one AWorldGenerator every frame (frame time, engine thread/GPU times,
 * draw calls, chunk counts, and the generation / meshing / remesh / streaming
 * milliseconds reported by FVoxelFrameStats) and writes a CSV to `Saved/Profiling/`
 * when recording stops. That CSV is the baseline the performance plan is measured
 * against: without it, every optimisation claim is an anecdote.
 *
 * It costs nothing when idle because IsTickable() returns false unless recording.
 * Start it from the console (`mdw.Bench.Start [label]`), from Blueprint, or
 * automatically with the `-VoxelBench` command line switch or `mdw.Bench.AutoStart 1`.
 * Standalone runs can use `-VoxelBenchWarmup=<seconds> -VoxelBenchFrames=<n>
 * -VoxelBenchQuit` to capture a steady state and exit without an editor or MCP.
 */
UCLASS()
class LAMPLIGHTER_API UVoxelBenchSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// -- USubsystem / UWorldSubsystem -------------------------------------
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// -- FTickableGameObject ----------------------------------------------
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;
	virtual void Tick(float DeltaTime) override;

	/**
	 * Begin sampling. Ignored (with a warning) if a run is already in progress.
	 *
	 * @param Label Short tag woven into the CSV file name, e.g. "rd8-fast" or "walk-north".
	 * @return True if a new recording started.
	 */
	UFUNCTION(BlueprintCallable, Category = "Voxel|Benchmark")
	bool StartRecording(const FString& Label = TEXT("run"));

	/**
	 * Stop sampling, write the CSV and log the frame-time summary.
	 *
	 * @return True if a recording was in progress and has been flushed to disk.
	 */
	UFUNCTION(BlueprintCallable, Category = "Voxel|Benchmark")
	bool StopRecording();

	/** Add a labelled sample, so a phase change (spawn, turn, teleport) is visible in the CSV. */
	UFUNCTION(BlueprintCallable, Category = "Voxel|Benchmark")
	void AddMarker(const FString& Marker);

	/** True while samples are being collected. */
	UFUNCTION(BlueprintPure, Category = "Voxel|Benchmark")
	bool IsRecording() const { return bRecording; }

	/** Absolute path of the CSV written by the last completed run (empty before the first). */
	UFUNCTION(BlueprintPure, Category = "Voxel|Benchmark")
	FString GetLastOutputPath() const { return LastOutputPath; }

	/** Bench: log a block mined through the Enhanced Input break action. */
	UFUNCTION()
	void HandleBenchBlockMined(const FIntVector& VoxelCoord, uint8 BlockID);

	/** Bench: log the crack stages driven by the mining action. */
	UFUNCTION()
	void HandleBenchCrackStageChanged(FIntVector VoxelCoord, int32 Stage);

private:
	FVector MovementTestStart = FVector::ZeroVector;
	/** Append one CSV row describing this frame. Marker may be null. */
	void AppendRow(const AWorldGenerator& Generator, float DeltaTime, const TCHAR* Marker);

	/** Resolve (and cache) the generator being sampled. */
	AWorldGenerator* ResolveGenerator();

	/** Write the collected rows and log the headline numbers. */
	void FlushToDisk();

	/** `Saved/Profiling/VoxelBench-<label>-<timestamp>.csv`. */
	static FString MakeDefaultOutputPath(const FString& Label);

	bool bRecording = false;

	/** Command-line run waiting for the world (and optional warmup) before sampling. */
	bool bAutoStartPending = false;
	bool bWarmupWaitsForLoad = false;
	bool bEarlySetupApplied = false;
	float WarmupRemainingSeconds = 0.0f;
	int32 AutoStopAfterFrames = 0;
	/** Wall-clock stop for acceptance soaks (-VoxelBenchSeconds); 0 = frames only. */
	float AutoStopAfterSeconds = 0.0f;
	bool bQuitWhenDone = false;
	bool bApplyGodMode = false;
	bool bNoMobs = false;
	bool bHasBenchPose = false;
	FVector BenchPoseLocation = FVector::ZeroVector;
	FRotator BenchPoseRotation = FRotator::ZeroRotator;

	/** Optional +X flight speed (cm/s) while recording; forces chunk streaming during the run. */
	float BenchTravelSpeed = 0.0f;

	/** Walk forward with real character physics instead of freezing the pawn. */
	bool bBenchWalk = false;

	/** Jump whenever possible while walking, so 1-block terrain steps do not stop the run. */
	bool bBenchJump = false;

	/** Remove every UMG widget for the run to measure its Game Thread/Slate cost. */
	bool bBenchNoUI = false;

	/** Remove the UI after this many recorded frames (0 = never); enables an in-run A/B. */
	int32 NoUIAtFrame = 0;

	/** Optional "itemId:count" granted once recording starts (UI/save validation). */
	FString BenchGiveItem;

	/** Clear the quick slots before granting BenchGiveItem (clean screenshot). */
	bool bBenchClearInventory = false;

	/** Open the native inventory once recording starts (screenshot validation). */
	bool bBenchOpenInventory = false;

	/** Build a cable/battery network next to the pose, force the generator offline at frame 200. */
	bool bBenchPowerTest = false;

	/** Purge the debug power network left in the saved world (one-shot maintenance run). */
	bool bBenchPurgePower = false;

	/** Load the item furnace and open its native panel for a screenshot. */
	bool bBenchFurnaceTest = false;

	/** Open the native furnace panel without servicing it (save/restore verification). */
	bool bBenchFurnaceShow = false;

	/** Build a 5-lamp network, force the generator offline and log the battery shedding. */
	bool bBenchPowerShedTest = false;

	/** Capture the quick-slot HUD after a -VoxelBenchGiveItem grant. */
	bool bBenchHudShot = false;

	/** Fill the nine quick slots with one item per family and capture the inventory icons. */
	bool bBenchIconGallery = false;

	/** Fill the nine quick slots with the crafted/power blocks and capture their icons. */
	bool bBenchIconGalleryBlocks = false;

	/** Dump the live WB_HUD / WB_QuickSlots widget trees to the log. */
	bool bBenchDumpHud = false;

	/** Place four planks in the crafting grid and capture the panel. */
	bool bBenchCraftTest = false;

	/** Open the crafting panel and capture before/after a real mouse drag (external input). */
	bool bBenchCraftDrag = false;

	/** Open the crafting panel with 7 planks and capture before/after a real right-click split. */
	bool bBenchCraftSplit = false;

	/** Open the full inventory with two stacks for drag/right-click validation. */
	bool bBenchInventoryDrag = false;

	/** Open the inventory with 8 planks for the 2x2 hand-craft validation. */
	bool bBenchInventoryCraft = false;

	/** Open the crafting table with 8 planks for the recipe-book validation. */
	bool bBenchRecipeBook = false;

	/** Give a table item, place it through the C++ placement path and interact with it. */
	bool bBenchPlaceTable = false;

	/** Remove crafting-table blocks left near the spawn by placement tests. */
	bool bBenchPurgeTables = false;

	/** Clear the per-voxel furnace states left by the furnace benches. */
	bool bBenchPurgeFurnaces = false;

	/** Open the native container panel with sample contents for a screenshot. */
	bool bBenchContainerTest = false;
	bool bBenchMenuShots = false;

	/** Exercise quick slots, inventory, close and drop through the controller's raw key path. */
	bool bBenchInputTest = false;

	/** Remap jump/mine/place and verify the new keys drive the real gameplay paths. */
	bool bBenchEnhancedInputTest = false;

	/** Remap a movement direction and verify the new key moves the pawn, the old key does not. */
	bool bBenchMovementTest = false;

	/** Exercise procedural audio, subtitles, crosshair fade and the accessibility scale. */
	bool bBenchFeedbackTest = false;

	/** Persist Jump=J and quit (run 1), then verify it reloads after a restart (run 2). */
	bool bBenchEnhancedPersistSet = false;
	bool bBenchEnhancedPersistCheck = false;

	/** Persist MoveForward=W and quit (run 1), then verify the IA_Move key after a restart. */
	bool bBenchMovePersistSet = false;
	bool bBenchMovePersistCheck = false;

	/** Open Settings > Contrôles (optionally mid-capture) for the rebinding screenshots. */
	bool bBenchControlsShot = false;

	/** Rebind QuickSlot3 to Q during the input test, then restore the defaults. */
	bool bBenchInputRebind = false;

	/** Run 1: persist Inventory=K and quit. Run 2: verify it reloads after a restart. */
	bool bBenchInputPersistSet = false;
	bool bBenchInputPersistCheck = false;

	/** Drive the player to 15% HP and 5% stamina, capture the blood overlay and breath state. */
	bool bBenchLowHpShot = false;

	/** Spawn one of each mob type and log stats, spawn distance and day/night aggression. */
	bool bBenchEcologyAudit = false;
	TArray<TWeakObjectPtr<AMobCharacter>> EcologyAuditMobs;

	/** Spawn a Rock Elemental at melee range and log the HP loss from its real attacks. */
	bool bBenchCombatTest = false;
	TWeakObjectPtr<AMobCharacter> CombatMob;

	bool bBenchSetupApplied = false;

	/** Teleport the pawn to BenchPose and freeze/walk it; applied before the warmup. */
	void ApplyBenchPose();

	/** Put the pawn on the terrain surface at BenchPose (X,Y) so jump/mine/place are valid. */
	void ApplyGroundedBenchPose();

	/** Find a flat +X run near BenchPose for a stable walking/footstep test. */
	bool FindFlatWalkPose(FVector& OutLocation) const;

	bool bBenchPoseApplied = false;
	FString PendingLabel;

	TArray<FString> Rows;
	TArray<float> FrameTimesMs;
	TArray<float> GameThreadTimesMs;
	TArray<float> RenderThreadTimesMs;
	TArray<float> GpuTimesMs;
	TArray<float> PresentedFps;
	double StartSeconds = 0.0;
	FString LastOutputPath;

	TWeakObjectPtr<AWorldGenerator> CachedGenerator;
	TWeakObjectPtr<UCraftingWidget> BenchCraftingWidget;
};
