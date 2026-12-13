#include "WorldGenerator.h"
#include "Simulation/WorldSimulationSubsystem.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ChunkActor.h"
#include "BlockItemPickup.h"
#include "ChaosBlockDestructionActor.h"
#include "BlockHighlightActor.h"
#include "BlockCrackActor.h"
#include "UObject/Interface.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"
#include "BaublesSystem.h"
#include "QuickSlotsInventorySystem.h"
#include "UI/WorldDescriptorSubsystem.h"
#include "UI/GameSettingsSubsystem.h"
#include "World/EntityRecordSubsystem.h"
#include "World/POIWorldSubsystem.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "PlayerVitalSystem.h"
#include "UI/LoadingScreenManager.h"
#include "UI/ContainerWidget.h"
#include "UI/CraftingWidget.h"
#include "UI/FurnaceWidget.h"
#include "UI/GameplayPlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Power/PowerRules.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/ConfigCacheIni.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "World/VoxelCollisionMesher.h"
#include "World/VoxelLightSources.h"
#include "World/VoxelMesher.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldGenerator, Log, All);

/** Plain worker output for one snapshot mesh job. */
struct FVoxelMeshResult
{
	FChunkMeshData Solid;
	FChunkMeshData NonSolid;
	FChunkMeshData Collision;
	TArray<FVoxelLightSource> LightSources;
};

namespace
{
	/** GameUserSettings.ini section/key holding the player's persisted render distance. */
	const TCHAR* const GRenderDistanceSection = TEXT("Lamplighter.GameSettings");
	const TCHAR* const GRenderDistanceKey = TEXT("RenderDistance");

	/** Leaf rendering mode: true = fast leaves (canopy culled), false = fancy leaves. */
	const TCHAR* const GFastLeavesKey = TEXT("FastLeaves");

	/** Foliage wind strength multiplier applied to MPC_World's WindStrength scalar. */
	const TCHAR* const GWindStrengthKey = TEXT("WindStrength");

	/** Material Parameter Collection that carries the runtime world knobs read by M_Global. */
	const TCHAR* const GWorldCollectionPath = TEXT("/Game/Materials/MPC_World.MPC_World");

	TAutoConsoleVariable<int32> CVarAsyncSnapshotMesh(
		TEXT("mdw.Voxel.AsyncSnapshotMesh"),
		1,
		TEXT("Build chunk meshes on a worker from immutable snapshots (0 = synchronous fallback)."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarAsyncGeneration(
		TEXT("mdw.Voxel.AsyncGeneration"),
		1,
		TEXT("Compute terrain/caves/ores on a worker; trees, POIs and saved deltas publish on the Game Thread (0 = synchronous generation)."),
		ECVF_Default);

	FAutoConsoleCommandWithWorldAndArgs GGiveItemCommand(
		TEXT("mdw.Items.Give"),
		TEXT("Usage: mdw.Items.Give <itemId> [count] - adds a registry item to the player's quick slots."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 1)
			{
				return;
			}
			const int32 ItemID = FCString::Atoi(*Args[0]);
			const int32 Count = Args.Num() >= 2 ? FMath::Max(1, FCString::Atoi(*Args[1])) : 1;
			if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
			{
				int32 Remaining = 0;
				UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
					Pawn, ItemID, Count, Remaining);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GSmeltCommand(
		TEXT("mdw.Smelt"),
		TEXT("Usage: mdw.Smelt <inputItemId> <fuelItemId> - smelts and adds the output to the quick slots."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 2)
			{
				return;
			}
			AWorldGenerator* Generator = nullptr;
			for (TActorIterator<AWorldGenerator> It(World); It; ++It)
			{
				Generator = *It;
				break;
			}
			if (!Generator)
			{
				return;
			}

			const int32 InputItem = FCString::Atoi(*Args[0]);
			const int32 FuelItem = FCString::Atoi(*Args[1]);
			int32 OutItem = 0;
			FString Message;
			const bool bSmelted = Generator->SmeltItemById(InputItem, FuelItem, OutItem, Message);
			UE_LOG(LogTemp, Display, TEXT("mdw.Smelt: %s"), *Message);

			if (bSmelted && OutItem > 0)
			{
				if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
				{
					int32 Remaining = 0;
					UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
						Pawn, OutItem, 1, Remaining);
				}
			}
		}));

	FAutoConsoleCommandWithWorld GPurgePowerTestCommand(
		TEXT("mdw.Power.PurgeTestNetwork"),
		TEXT("Removes the power-test network left near the benchmark spawn."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World)
			{
				return;
			}
			for (TActorIterator<AWorldGenerator> It(World); It; ++It)
			{
				It->PurgePowerTestNetwork();
				break;
			}
		}));

	FAutoConsoleCommandWithWorld GPowerGiveKitCommand(
		TEXT("mdw.Power.GiveKit"),
		TEXT("Add one generator, two electric lamps and four coal to the player's quick slots."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World)
			{
				return;
			}
			for (TActorIterator<AWorldGenerator> It(World); It; ++It)
			{
				It->GivePowerKit();
				break;
			}
		}));

	FAutoConsoleCommandWithWorld GPowerStatusCommand(
		TEXT("mdw.Power.Status"),
		TEXT("Log the active generator and its burn budget."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World)
			{
				return;
			}
			for (TActorIterator<AWorldGenerator> It(World); It; ++It)
			{
				UE_LOG(LogWorldGenerator, Log,
					TEXT("Power: active=%s burn=%.1fs generator=(%d, %d, %d)"),
					It->IsGeneratorActive() ? TEXT("yes") : TEXT("no"),
					It->GetGeneratorBurnRemaining(),
					It->GetGeneratorVoxel().X,
					It->GetGeneratorVoxel().Y,
					It->GetGeneratorVoxel().Z);
				break;
			}
		}));
}

AWorldGenerator::AWorldGenerator()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f; // Tick 20 times per second for streaming efficiency

	// Hard asset references ensure cooker packages these into standalone .exe builds
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MatFinder(TEXT("/Game/Materials/M_Global.M_Global"));
	if (MatFinder.Succeeded())
	{
		TerrainMaterial = MatFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UDataTable> TableFinder(TEXT("/Game/Data/Block_DataTable.Block_DataTable"));
	if (TableFinder.Succeeded())
	{
		BlockDataTable = TableFinder.Object;
	}

	static ConstructorHelpers::FClassFinder<AChunkActor> ChunkFinder(TEXT("/Game/General_Blueprints/Blocks/BP_ChunkActor.BP_ChunkActor_C"));
	if (ChunkFinder.Succeeded())
	{
		ChunkActorClass = ChunkFinder.Class;
	}

	MiningQueueSystem = CreateDefaultSubobject<UMiningQueueSystem>(TEXT("MiningQueueSystem"));
	MiningQueueSystem->OnBlockMiningCompleted.AddDynamic(this, &AWorldGenerator::HandleBlockMiningCompleted);
	CraftingSmeltingSystem = CreateDefaultSubobject<UCraftingSmeltingSystem>(TEXT("CraftingSmeltingSystem"));
	DayNightCycleSystem = CreateDefaultSubobject<UDayNightCycleSystem>(TEXT("DayNightCycleSystem"));
	MobSpawnerSystem = CreateDefaultSubobject<UMobSpawnerSystem>(TEXT("MobSpawnerSystem"));
}

void AWorldGenerator::BeginPlay()
{
	Super::BeginPlay();

	// A world launched from the title screen carries its descriptor in the game instance.
	// Consume it before Noise.SetSeed() and before the save path is derived from the seed.
	if (UWorldDescriptorSubsystem* Descriptors = UWorldDescriptorSubsystem::Get(this))
	{
		if (Descriptors->HasPendingWorld())
		{
			const FWorldDescriptor Descriptor = Descriptors->ConsumePendingWorld();
			WorldSeed = Descriptor.Seed;
			if (!Descriptor.WorldName.IsEmpty())
			{
				WorldName = Descriptor.WorldName;
			}
			UE_LOG(LogTemp, Log, TEXT("WorldGenerator: launching world '%s' with seed %d"),
				*Descriptor.WorldName, Descriptor.Seed);
		}
	}

	if (!TerrainMaterial)
	{
		TerrainMaterial = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/Materials/M_Global.M_Global")));
	}
	if (!BlockDataTable)
	{
		BlockDataTable = Cast<UDataTable>(StaticLoadObject(UDataTable::StaticClass(), nullptr, TEXT("/Game/Data/Block_DataTable.Block_DataTable")));
	}

	Noise.SetSeed(WorldSeed);
	InitializeBlockCache();

	// Restore the player's saved render distance before the first streaming pass.
	LoadRenderDistanceSetting();

	// Same for the leaf rendering mode: it changes face culling, so first-generation chunks
	// must already use the player's choice.
	LoadFastLeavesSetting();

	// The wind strength lives in MPC_World, not in the mesh: load it and push it before the
	// first chunk is drawn so the canopy does not start still and then snap into motion.
	LoadWindStrengthSetting();
	if (!WorldParameterCollection)
	{
		WorldParameterCollection = Cast<UMaterialParameterCollection>(
			StaticLoadObject(UMaterialParameterCollection::StaticClass(), nullptr, GWorldCollectionPath));
	}
	ApplyWindStrengthSetting();

	if (!ChunkActorClass)
	{
		ChunkActorClass = LoadClass<AChunkActor>(nullptr, TEXT("/Game/General_Blueprints/Blocks/BP_ChunkActor.BP_ChunkActor_C"));
		if (!ChunkActorClass)
		{
			ChunkActorClass = LoadClass<AChunkActor>(nullptr, TEXT("/Game/Blueprints/BP_ChunkActor.BP_ChunkActor_C"));
		}
		if (!ChunkActorClass)
		{
			ChunkActorClass = LoadClass<AChunkActor>(nullptr, TEXT("/Game/BP_ChunkActor.BP_ChunkActor_C"));
		}
		if (ChunkActorClass)
		{
			UE_LOG(LogTemp, Log, TEXT("WorldGenerator: Auto-loaded BP_ChunkActor class: %s"), *ChunkActorClass->GetName());
		}
	}

	FActorSpawnParameters HighlightParams;
	HighlightParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	BlockHighlightActor = GetWorld()->SpawnActor<ABlockHighlightActor>(ABlockHighlightActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, HighlightParams);

	WorldSavePath = FPaths::ProjectSavedDir() / TEXT("SaveGames") / FString::Printf(TEXT("World_%d"), WorldSeed);

	// Never delete this directory at startup: it holds every player edit. A terrain-parameter
	// change must be handled by a format version stored in the chunk file, not by wiping data.
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	PlatformFile.CreateDirectoryTree(*WorldSavePath);

	if (UEntityRecordSubsystem* Records = GetWorld()->GetSubsystem<UEntityRecordSubsystem>())
	{
		Records->LoadRecords(this);
	}

	// Resume player, time, weather, and quick-slot state. Chunks and entity records restore
	// through their own files. A world without World.dat (legacy save or a fresh world) starts
	// with empty quickslots rather than inheriting the static slots of a previous world.
	bHasLoadedSaveData = LoadWorldState();
	if (!bHasLoadedSaveData)
	{
		UQuickSlotsInventorySystem::ClearAllQuickSlots();
		BatteryCharges.Reset();
	}

	// Initial player positioning check. A resumed world streams around the saved position even
	// when the pawn has not been spawned yet.
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (bHasLoadedSaveData && LoadedSaveData.bHasPlayerState)
	{
		CurrentPlayerChunkCoord = WorldLocationToChunkCoord(LoadedSaveData.PlayerLocation);
		bHasPlayerCoord = true;
		bPendingPlayerRestore = true;
	}
	else if (PC && PC->GetPawn())
	{
		CurrentPlayerChunkCoord = WorldLocationToChunkCoord(PC->GetPawn()->GetActorLocation());
		bHasPlayerCoord = true;
	}
	else
	{
		CurrentPlayerChunkCoord = FChunkCoord(0, 0);
		bHasPlayerCoord = true;
	}

	// Initialize torch light pool before any chunk generation that may need it
	InitializeTorchLightPool();

	// Spawn gate: show the loading screen in every load path (menu travel and PIE/direct map
	// start), freeze the pawn before physics can pull it through unmeshed terrain, generate and
	// mesh the immediate 5x5 area, then place it on collision-ready ground. Input stays locked
	// until the whole render-distance ring is loaded.
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (ULoadingScreenManager* Loading = GameInstance->GetSubsystem<ULoadingScreenManager>())
		{
			Loading->BeginWorldLoad();
		}
	}

	bWorldSpawnReady = false;
	bPlayerReleased = false;
	WorldSpawnGateStartSeconds = FPlatformTime::Seconds();
	NextLoadTraceSeconds = 0.0;
	if (PC)
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
	}
	if (PC && PC->GetPawn())
	{
		FreezePlayerForSpawn(PC->GetPawn(), PC);
	}

	EnsureSpawnChunksAround(CurrentPlayerChunkCoord);
	TryCompleteWorldSpawn();

	UpdateChunkStreaming();
}

void AWorldGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SaveWorld();
	Super::EndPlay(EndPlayReason);
}

void AWorldGenerator::Tick(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator::Tick);
	Super::Tick(DeltaTime);

	if (!bWorldSpawnReady)
	{
		TryCompleteWorldSpawn();
	}

	if (bPendingPlayerRestore && bWorldSpawnReady)
	{
		ApplyLoadedPlayerState();
	}

	if (UWorldSimulationSubsystem* Simulation = GetWorld()->GetSubsystem<UWorldSimulationSubsystem>())
	{
		Simulation->RecordLegacyExecution(ELegacySimulationProbe::WorldStreaming);
	}

	// Diagnostic counters describe this tick only; every measurement below accumulates into it.
	LastFrameStats = FVoxelFrameStats();

	// Track player chunk
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->GetPawn())
	{
		FChunkCoord NewCoord = WorldLocationToChunkCoord(PC->GetPawn()->GetActorLocation());
		if (NewCoord != CurrentPlayerChunkCoord || !bHasPlayerCoord)
		{
			CurrentPlayerChunkCoord = NewCoord;
			bHasPlayerCoord = true;
			UpdateChunkStreaming();
		}
	}

	RescueFallenPlayer();

	ProcessGenerationQueue();
	ProcessNeighborRemeshes();
	ProcessRemeshQueue();
	GuardPlayerCollision();
	UpdateTargetBlockHighlight();
	EnsureDestroySystemConfigured();
	EnsureDropItemBound();
	EnsureMeleeBound();
	UpdateMeleeInputConsumption();

	// Update active concurrent mining queue via modular subsystem (placeholder for future C++ queue route).
	TArray<FIntVector> CompletedVoxels;
	if (MiningQueueSystem)
	{
		MiningQueueSystem->TickQueue(DeltaTime, CompletedVoxels);

		for (const FIntVector& Coord : CompletedVoxels)
		{
			uint8 DroppedID = 0;
			BreakBlockAtVoxel(Coord.X, Coord.Y, Coord.Z, DroppedID);
		}

		ActiveMiningTasks = MiningQueueSystem->GetActiveMiningTasks();
	}

	// Crack overlays are driven directly by AC_DestroySystem in gameplay (see WorldGenerator::UpdateCrackMining).
	// The C++ update is not called every tick to keep progress authoritative from the Blueprint timers.

	// Update furnace smelting timers via modular subsystem
	if (CraftingSmeltingSystem)
	{
		CraftingSmeltingSystem->TickFurnace(DeltaTime);
		CraftingSmeltingSystem->TickItemFurnace(DeltaTime);
		CraftingSmeltingSystem->TickItemFurnaces(DeltaTime);
		FurnaceBurnTimeRemaining = CraftingSmeltingSystem->FurnaceBurnTimeRemaining;
		FurnaceTotalBurnTime = CraftingSmeltingSystem->FurnaceTotalBurnTime;
		FurnaceSmeltProgress = CraftingSmeltingSystem->FurnaceSmeltProgress;
	}

	TickPower(DeltaTime);

	if (bPlayerReleased)
	{
		const double NowSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		if (NowSeconds >= NextChunkAuditSeconds)
		{
			NextChunkAuditSeconds = NowSeconds + 2.0;
			AuditActiveChunks();
		}
	}

	// Release only after this frame's generation/mesh publication: checking earlier can pass
	// just before ProcessGenerationQueue publishes another chunk and queues its neighbours.
	if (bWorldSpawnReady && !bPlayerReleased)
	{
		LogLoadProgress();
		const bool bLoadComplete = IsWorldLoadComplete();
		if (bLoadComplete || (FPlatformTime::Seconds() - WorldSpawnGateStartSeconds) > 20.0)
		{
			ReleasePlayerAfterLoad();
		}
	}
}

void AWorldGenerator::InitializeBlockCache()
{
	// Default fallback mappings matching standard Minecraft textures
	// BlockID: Top, Bottom, Side, Front, bTransparent
	auto RegisterDefault = [this](uint8 ID, int32 Top, int32 Bottom, int32 Side, int32 Front, bool bTrans = false)
	{
		FBlockTextureData Data;
		Data.TopTexture = Top;
		Data.BottomTexture = Bottom;
		Data.SideTexture = Side;
		Data.FrontTexture = Front;
		Data.bIsTransparent = bTrans;
		BlockTextureCache.Add(ID, Data);
		if (bTrans)
		{
			TransparentBlockIDs.Add(ID);
		}
	};

	TransparentBlockIDs.Add(0); // Air is transparent

	// Default fallback mappings matching the user's Global_Textures_Array
	RegisterDefault(1,  14, 14, 14, 14);       // Dirt
	RegisterDefault(2,  27, 14, 26, 26);       // Grass (Top=27 grass_block_top, Bottom=14 dirt, Side=26 grass_block_side)
	RegisterDefault(3,  6, 6, 6, 6);           // Cobblestone
	RegisterDefault(4,  35, 35, 35, 35);       // Stone (35 stone)
	RegisterDefault(5,  32, 32, 31, 31);       // Wood Log (Top/Bottom=32 oak_log_top, Side=31 oak_log)
	RegisterDefault(6,  33, 33, 33, 33);       // Wood Planks (33 oak_planks)
	RegisterDefault(7,  29, 29, 29, 29);       // Iron Ore (29 iron_ore)
	RegisterDefault(8,  28, 28, 28, 28);       // Iron Block (28 iron_block)
	RegisterDefault(9,  25, 25, 25, 25);       // Gold Ore (25 gold_ore)
	RegisterDefault(10, 24, 24, 24, 24);       // Gold Block (24 gold_block)
	RegisterDefault(11, 13, 13, 13, 13);       // Diamond Ore (13 diamond_ore)
	RegisterDefault(12, 12, 12, 12, 12);       // Diamond Block (12 diamond_block)
	RegisterDefault(13, 16, 16, 16, 16);       // Emerald Ore (16 emerald_ore)
	RegisterDefault(14, 15, 15, 15, 15);       // Emerald Block (15 emerald_block)
	RegisterDefault(15, 9, 33, 8, 7);          // Crafting Table (Top=9, Bottom=33, Side=8, Front=7)
	RegisterDefault(16, 22, 22, 21, 19);       // Furnace (Top=22, Bottom=22, Side=21, Front=19)
	RegisterDefault(17, 30, 30, 30, 30, true); // Leaves (30 leaves, transparent)
	RegisterDefault(18, 34, 34, 34, 34);       // Sand (34 sand)
	RegisterDefault(19, 36, 36, 36, 36, true); // Torch (36 torch, transparent)
	RegisterDefault(20, 2, 0, 1, 1);           // Barrel (Top=2, Bottom=0, Side=1, Front=1)
	RegisterDefault(21, 23, 23, 23, 23, true); // Glass (23 glass, transparent)
	RegisterDefault(22, 33, 33, 33, 33, true); // Fence (33 planks)
	RegisterDefault(23, 33, 33, 33, 33, true); // Fence Door
	RegisterDefault(24, 10, 10, 10, 10, true); // Door (10 dark_oak_door_bottom)
	// Bedrock and Water have no dedicated slice in Global_Textures_Array (37 slices, see
	// Docs/BLOCK_REGISTRY.md). Reuse the closest existing one instead of shifting the table:
	// Bedrock reads as stone, Water as glass. Keep the comment on the line it describes.
	RegisterDefault(25, 35, 35, 35, 35);       // Bedrock -> stone (35); no bedrock slice
	RegisterDefault(26, 23, 23, 23, 23, true); // Water placeholder -> glass (23), transparent
	RegisterDefault(27, 5, 5, 5, 5);           // Coal Ore (5 coal_ore)
	RegisterDefault(28, 28, 28, 28, 19);       // Generator (iron casing, furnace front)
	RegisterDefault(29, 24, 24, 24, 24);       // Electric Lamp (gold/sodium block)
	RegisterDefault(30, 8, 8, 8, 8);           // Battery (iron casing, provisional)
	RegisterDefault(31, 22, 22, 22, 22);       // Cable (furnace-metal casing, provisional)

	// If a DataTable is assigned, read its actual row properties via reflection
	if (BlockDataTable)
	{
		const UScriptStruct* RowStruct = BlockDataTable->GetRowStruct();
		if (RowStruct)
		{
			for (auto It = BlockDataTable->GetRowMap().CreateConstIterator(); It; ++It)
			{
				const uint8* RowData = It.Value();
				if (!RowData) continue;

				int32 BlockID = 0;
				int32 SideTex = 0;
				int32 TopTex = 0;
				int32 FrontTex = 0;
				int32 BottomTex = 0;
				bool bRowTransparent = false;
				bool bHasTransparentProperty = false;

				for (TFieldIterator<FProperty> PropIt(RowStruct); PropIt; ++PropIt)
				{
					FProperty* Prop = *PropIt;
					const FString PropName = Prop->GetName();

					if (PropName.Contains(TEXT("BlockID"), ESearchCase::IgnoreCase))
					{
						if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
						{
							BlockID = IntProp->GetPropertyValue_InContainer(RowData);
						}
					}
					else if (PropName.Contains(TEXT("Transparent"), ESearchCase::IgnoreCase))
					{
						if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Prop))
						{
							bRowTransparent = BoolProp->GetPropertyValue_InContainer(RowData);
							bHasTransparentProperty = true;
						}
					}
					else if (PropName.Contains(TEXT("Side"), ESearchCase::IgnoreCase) && PropName.Contains(TEXT("Texture"), ESearchCase::IgnoreCase))
					{
						if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
						{
							SideTex = IntProp->GetPropertyValue_InContainer(RowData);
						}
					}
					else if (PropName.Contains(TEXT("Top"), ESearchCase::IgnoreCase) && PropName.Contains(TEXT("Texture"), ESearchCase::IgnoreCase))
					{
						if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
						{
							TopTex = IntProp->GetPropertyValue_InContainer(RowData);
						}
					}
					else if (PropName.Contains(TEXT("Front"), ESearchCase::IgnoreCase) && !PropName.Contains(TEXT("Active"), ESearchCase::IgnoreCase))
					{
						if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
						{
							FrontTex = IntProp->GetPropertyValue_InContainer(RowData);
						}
					}
					else if (PropName.Contains(TEXT("Bottom"), ESearchCase::IgnoreCase))
					{
						if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
						{
							BottomTex = IntProp->GetPropertyValue_InContainer(RowData);
						}
					}
				}

				// Only override if the row has been customized (not dummy values: Side=0, Top=1, Front=2, Bottom=4)
				const bool bIsDummyRow = (SideTex == 0 && TopTex == 1 && FrontTex == 2 && BottomTex == 4);
				if (BlockID > 0 && !bIsDummyRow)
				{
					FBlockTextureData Data;
					Data.TopTexture = TopTex;
					Data.BottomTexture = BottomTex;
					Data.SideTexture = SideTex;
					Data.FrontTexture = FrontTex;
					// A row that declares its own transparency wins; otherwise fall back to the
					// blocks that are visually see-through in the current texture set.
					Data.bIsTransparent = bHasTransparentProperty
						? bRowTransparent
						: (BlockID == 17 || BlockID == 19 || BlockID == 21 ||
						   BlockID == 22 || BlockID == 23 || BlockID == 24 || BlockID == 26);
					BlockTextureCache.Add(static_cast<uint8>(BlockID), Data);

					// Keep the face-culling set in sync: transparency read from the DataTable was
					// previously computed and then dropped, so those blocks never got culling.
					if (Data.bIsTransparent)
					{
						TransparentBlockIDs.Add(static_cast<uint8>(BlockID));
					}
				}
			}
		}
	}
}

int32 AWorldGenerator::GetTextureForBlock(uint8 BlockID, EBlockFace Face) const
{
	const FBlockTextureData* Found = BlockTextureCache.Find(BlockID);
	if (Found)
	{
		return Found->GetTextureForFace(Face);
	}
	return 0;
}

bool AWorldGenerator::IsTopFaceIsotropic(uint8 BlockID) const
{
	switch (static_cast<EBlockType>(BlockID))
	{
	case EBlockType::Grass:
	case EBlockType::Dirt:
	case EBlockType::Cobblestone:
	case EBlockType::Stone:
	case EBlockType::Sand:
	case EBlockType::Wood_Log:       // ring pattern on the top/bottom caps
	case EBlockType::Iron_Ore:
	case EBlockType::Iron_Block:
	case EBlockType::Gold_Ore:
	case EBlockType::Gold_Block:
	case EBlockType::Diamond_Ore:
	case EBlockType::Diamond_Block:
	case EBlockType::Emerald_Ore:
	case EBlockType::Emerald_Block:
	case EBlockType::Coal_Ore:
	case EBlockType::Leaves:
	case EBlockType::Glass:
		return true;

	default:
		// Planks, crafting tables, furnaces, barrels, doors... are directional.
		return false;
	}
}

bool AWorldGenerator::IsNaturalTerrainBlock(uint8 BlockID) const
{
	switch (static_cast<EBlockType>(BlockID))
	{
	case EBlockType::Grass:
	case EBlockType::Dirt:
	case EBlockType::Cobblestone:
	case EBlockType::Stone:
	case EBlockType::Sand:
		return true;

	default:
		return false;
	}
}

void AWorldGenerator::GetSurfaceMaterialWeightGrid(int32 BaseX, int32 BaseY, int32 SizeX, int32 SizeY,
	TArray<float>& OutGrass, TArray<float>& OutSand, TArray<float>& OutStone) const
{
	const int32 Stride = SizeX + 1;
	const int32 Count = (SizeY + 1) * Stride;

	OutGrass.SetNumUninitialized(Count);
	OutSand.SetNumUninitialized(Count);
	OutStone.SetNumUninitialized(Count);

	for (int32 Index = 0; Index < Count; ++Index)
	{
		OutGrass[Index] = 1.0f;
		OutSand[Index] = 0.0f;
		OutStone[Index] = 0.0f;
	}

	if (!bEnableTopTextureBlending || BiomeBlendStrength <= 0.0f || BiomeBlendWidth <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	// Sample the biome fields once per grid point (plus a one-cell apron) and keep the
	// signed distances to the thresholds GetBiomeAt() classifies the surface block with.
	// The block ID flips exactly on those contours, so the 50% point of the cross-fade has
	// to sit on them too - otherwise the two sides of a border end up at different weights
	// and the seam reads as a hard line.
	const int32 FieldStride = SizeX + 3;
	TArray<float> DesertDist;
	TArray<float> StoneDist;
	DesertDist.SetNumUninitialized((SizeY + 3) * FieldStride);
	StoneDist.SetNumUninitialized((SizeY + 3) * FieldStride);

	for (int32 Y = -1; Y <= SizeY + 1; ++Y)
	{
		for (int32 X = -1; X <= SizeX + 1; ++X)
		{
			float Continental = 0.0f;
			float Temp = 0.0f;
			float Moisture = 0.0f;
			SampleBiomeFields(BaseX + X, BaseY + Y, Continental, Temp, Moisture);

			const int32 Index = (Y + 1) * FieldStride + (X + 1);
			DesertDist[Index] = FMath::Min(Temp - 0.60f, 0.40f - Moisture);
			StoneDist[Index] = Continental - 0.35f;
		}
	}

	// Width in blocks, so the fade does not stretch to dozens of blocks where the fields
	// happen to be flat. The plateau keeps the shared corner between two differently
	// classified blocks pinned at exactly 0.5 on both sides.
	const float WidthBlocks = FMath::Max(BiomeBlendWidth * BiomeBlendStrength, 0.01f);
	const float PlateauBlocks = 0.75f;

	// Smooth 0..1 membership of a field's region: exactly 0.5 on the contour, 1 well
	// inside it, 0 well outside. Both sides of a border meet at 0.5, while deep inside a
	// biome the material reaches a full 1.0 instead of stalling at 0.5 (which used to
	// leave the whole desert as a permanent 50/50 grass/sand wash).
	auto EvalBlend = [&](const TArray<float>& Field, int32 GX, int32 GY) -> float
	{
		const int32 Index = (GY + 1) * FieldStride + (GX + 1);
		const float Distance = Field[Index];

		// Central differences give the perpendicular distance in blocks.
		const float GradX = 0.5f * (Field[Index + 1] - Field[Index - 1]);
		const float GradY = 0.5f * (Field[Index + FieldStride] - Field[Index - FieldStride]);
		const float Gradient = FMath::Max(FMath::Sqrt(GradX * GradX + GradY * GradY), 1.0e-5f);
		const float BlocksToBorder = FMath::Abs(Distance) / Gradient;

		const float T = FMath::SmoothStep(PlateauBlocks, PlateauBlocks + WidthBlocks, BlocksToBorder);
		return (Distance >= 0.0f) ? (0.5f + 0.5f * T) : (0.5f - 0.5f * T);
	};

	for (int32 GY = 0; GY <= SizeY; ++GY)
	{
		for (int32 GX = 0; GX <= SizeX; ++GX)
		{
			const int32 Index = GY * Stride + GX;

			const float Sand = EvalBlend(DesertDist, GX, GY);
			const float Stone = EvalBlend(StoneDist, GX, GY);

			// Sand dominates the desert, stone the mountains, grass everywhere else. Each
			// factor is 0.5 on its own contour, so whichever pair straddles a border
			// normalizes to exactly 0.5/0.5 there.
			const float SandWeight = Sand * (1.0f - Stone);
			const float StoneWeight = Stone * (1.0f - Sand);
			const float GrassWeight = (1.0f - Sand) * (1.0f - Stone);

			const float WeightSum = SandWeight + StoneWeight + GrassWeight;
			if (WeightSum <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			const float Inv = 1.0f / WeightSum;
			OutGrass[Index] = GrassWeight * Inv;
			OutSand[Index] = SandWeight * Inv;
			OutStone[Index] = StoneWeight * Inv;
		}
	}
}

void AWorldGenerator::GetSurfaceMaterialWeights(int32 WorldX, int32 WorldY, float& OutGrass, float& OutSand, float& OutStone) const
{
	// Single-point query (Blueprint / diagnostics): evaluate a 2x2 grid offset so the
	// requested column lands on a real grid point with a full gradient apron.
	TArray<float> Grass;
	TArray<float> Sand;
	TArray<float> Stone;
	GetSurfaceMaterialWeightGrid(WorldX - 1, WorldY - 1, 1, 1, Grass, Sand, Stone);

	const int32 Index = 1 * 2 + 1;
	OutGrass = Grass[Index];
	OutSand = Sand[Index];
	OutStone = Stone[Index];
}

bool AWorldGenerator::IsBlockTransparent(uint8 BlockID) const
{
	return TransparentBlockIDs.Contains(BlockID);
}

FChunkCoord AWorldGenerator::WorldLocationToChunkCoord(const FVector& WorldLocation) const
{
	const float ChunkWidth = static_cast<float>(CHUNK_SIZE_X) * BlockScale;
	const float ChunkLength = static_cast<float>(CHUNK_SIZE_Y) * BlockScale;

	return FChunkCoord(
		FMath::FloorToInt(WorldLocation.X / ChunkWidth),
		FMath::FloorToInt(WorldLocation.Y / ChunkLength)
	);
}

void AWorldGenerator::WorldLocationToVoxelCoord(const FVector& WorldLocation, int32& OutX, int32& OutY, int32& OutZ) const
{
	OutX = FMath::FloorToInt(WorldLocation.X / BlockScale);
	OutY = FMath::FloorToInt(WorldLocation.Y / BlockScale);
	OutZ = FMath::FloorToInt(WorldLocation.Z / BlockScale);
}

bool AWorldGenerator::GetVoxelAt(int32 WorldBlockX, int32 WorldBlockY, int32 WorldBlockZ, uint8& OutBlockID) const
{
	if (WorldBlockZ < 0 || WorldBlockZ >= ChunkHeight)
	{
		OutBlockID = 0;
		return false;
	}

	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(WorldBlockX) / static_cast<float>(CHUNK_SIZE_X));
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(WorldBlockY) / static_cast<float>(CHUNK_SIZE_Y));

	const FChunkCoord TargetCoord(ChunkX, ChunkY);
	if (AChunkActor* const* FoundChunk = ActiveChunks.Find(TargetCoord))
	{
		if (FoundChunk && IsValid(*FoundChunk))
		{
			int32 LocalX = WorldBlockX - (ChunkX * CHUNK_SIZE_X);
			int32 LocalY = WorldBlockY - (ChunkY * CHUNK_SIZE_Y);
			OutBlockID = (*FoundChunk)->GetBlock(LocalX, LocalY, WorldBlockZ);
			return true;
		}
	}

	OutBlockID = 0;
	return false;
}

int32 AWorldGenerator::GetHeightAtVoxel(const int32 WorldBlockX, const int32 WorldBlockY) const
{
	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(WorldBlockX) / static_cast<float>(CHUNK_SIZE_X));
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(WorldBlockY) / static_cast<float>(CHUNK_SIZE_Y));
	AChunkActor* const* FoundChunk = ActiveChunks.Find(FChunkCoord(ChunkX, ChunkY));
	if (!FoundChunk || !IsValid(*FoundChunk))
	{
		return -1;
	}

	const int32 LocalX = WorldBlockX - ChunkX * CHUNK_SIZE_X;
	const int32 LocalY = WorldBlockY - ChunkY * CHUNK_SIZE_Y;
	return (*FoundChunk)->GetHeightAt(LocalX, LocalY);
}

void AWorldGenerator::EnsureMeshLookupCache() const
{
	if (bMeshLookupCacheValid)
	{
		return;
	}

	const int32 HighestBlockID = static_cast<int32>(EBlockType::Cable);
	const int32 FaceCount = (HighestBlockID + 1) * 6;
	MeshFaceTextureCache.SetNumZeroed(FaceCount);
	MeshTransparentCache.SetNumZeroed(HighestBlockID + 1);
	MeshIsotropicCache.SetNumZeroed(HighestBlockID + 1);

	for (int32 BlockID = 0; BlockID <= HighestBlockID; ++BlockID)
	{
		const uint8 ID = static_cast<uint8>(BlockID);
		for (int32 Face = 0; Face < 6; ++Face)
		{
			MeshFaceTextureCache[BlockID * 6 + Face] = GetTextureForBlock(
				ID, static_cast<EBlockFace>(Face));
		}
		MeshTransparentCache[BlockID] = IsBlockTransparent(ID) ? 1 : 0;
		MeshIsotropicCache[BlockID] = IsTopFaceIsotropic(ID) ? 1 : 0;
	}

	bMeshLookupCacheValid = true;
}

void AWorldGenerator::GetMeshLookupTables(
	TArray<int32>& OutFaceTextures,
	TArray<uint8>& OutTransparent,
	TArray<uint8>& OutIsotropic) const
{
	EnsureMeshLookupCache();
	OutFaceTextures = MeshFaceTextureCache;
	OutTransparent = MeshTransparentCache;
	OutIsotropic = MeshIsotropicCache;
}

bool AWorldGenerator::GetBlockAtWorldLocation(const FVector& WorldLocation, uint8& OutBlockID) const
{
	int32 VoxelX, VoxelY, VoxelZ;
	WorldLocationToVoxelCoord(WorldLocation, VoxelX, VoxelY, VoxelZ);
	return GetVoxelAt(VoxelX, VoxelY, VoxelZ, OutBlockID);
}

void AWorldGenerator::LoadRenderDistanceSetting()
{
	if (UGameSettingsSubsystem* Settings = UGameSettingsSubsystem::Get(this))
	{
		RenderDistance = FMath::Clamp(Settings->GetRenderDistance(), MinRenderDistance, MaxRenderDistance);
		UE_LOG(LogWorldGenerator, Log, TEXT("Render distance = %d chunks (radius), restored from GameSettingsSubsystem"), RenderDistance);
	}
	else
	{
		UE_LOG(LogWorldGenerator, Log, TEXT("Render distance = %d chunks (radius), using default (no subsystem)"), RenderDistance);
	}
}

void AWorldGenerator::SaveRenderDistanceSetting() const
{
	// The subsystem is the single writer. No-op here.
}

int32 AWorldGenerator::SetRenderDistance(int32 NewRenderDistance)
{
	const int32 ClampedRenderDistance = FMath::Clamp(NewRenderDistance, MinRenderDistance, MaxRenderDistance);
	if (ClampedRenderDistance == RenderDistance)
	{
		return RenderDistance;
	}

	RenderDistance = ClampedRenderDistance;
	if (UGameSettingsSubsystem* Settings = UGameSettingsSubsystem::Get(this))
	{
		Settings->SetRenderDistance(ClampedRenderDistance);
	}

	// Streaming needs a player chunk coordinate; before BeginPlay the value is only stored and persisted.
	if (bHasPlayerCoord)
	{
		UpdateChunkStreaming();
	}

	UE_LOG(LogWorldGenerator, Log, TEXT("Render distance set to %d chunks (radius)"), RenderDistance);
	return RenderDistance;
}

void AWorldGenerator::LoadFastLeavesSetting()
{
	if (UGameSettingsSubsystem* Settings = UGameSettingsSubsystem::Get(this))
	{
		bFastLeaves = Settings->GetFastLeaves();
		UE_LOG(LogWorldGenerator, Log, TEXT("Fast leaves = %s (restored from GameSettingsSubsystem)"), bFastLeaves ? TEXT("true") : TEXT("false"));
	}
	else
	{
		UE_LOG(LogWorldGenerator, Log, TEXT("Fast leaves = %s (using default, no subsystem)"), bFastLeaves ? TEXT("true") : TEXT("false"));
	}
}

void AWorldGenerator::SaveFastLeavesSetting() const
{
	// The subsystem is the single writer. No-op here.
}

bool AWorldGenerator::SetFastLeaves(bool bNewFastLeaves)
{
	if (bNewFastLeaves == bFastLeaves)
	{
		return bFastLeaves;
	}

	bFastLeaves = bNewFastLeaves;
	if (UGameSettingsSubsystem* Settings = UGameSettingsSubsystem::Get(this))
	{
		Settings->SetFastLeaves(bNewFastLeaves);
	}

	// The flag is stored but deliberately does not change the mesh yet: culling the
	// contact between two leaves while the leaf texture stays alpha-tested turns the
	// canopy into a hollow shell. Revive it only once leaves are genuinely opaque
	// (vertex-colour channel R + Opacity Mask in M_Global, see the performance plan).
	UE_LOG(LogWorldGenerator, Log, TEXT("Fast leaves preference stored as %s (no visual effect until opaque leaves land)"),
		bFastLeaves ? TEXT("true") : TEXT("false"));

	return bFastLeaves;
}

void AWorldGenerator::LoadWindStrengthSetting()
{
	if (UGameSettingsSubsystem* Settings = UGameSettingsSubsystem::Get(this))
	{
		WindStrength = FMath::Clamp(Settings->GetWindStrength(), MinWindStrength, MaxWindStrength);
		UE_LOG(LogWorldGenerator, Log, TEXT("Wind strength = %.2f (restored from GameSettingsSubsystem)"), WindStrength);
	}
	else
	{
		UE_LOG(LogWorldGenerator, Log, TEXT("Wind strength = %.2f (using default, no subsystem)"), WindStrength);
	}
}

void AWorldGenerator::SaveWindStrengthSetting() const
{
	// The subsystem is the single writer. No-op here.
}

void AWorldGenerator::ApplyWindStrengthSetting() const
{
	if (!WorldParameterCollection)
	{
		return;
	}

	// A parameter collection is global state: one write drives every chunk's M_Global,
	// so no per-chunk material instance is needed and no mesh is touched.
	UKismetMaterialLibrary::SetScalarParameterValue(
		GetWorld(),
		WorldParameterCollection,
		TEXT("WindStrength"),
		WindStrength);
}

float AWorldGenerator::SetWindStrength(float NewWindStrength)
{
	const float ClampedWindStrength = FMath::Clamp(NewWindStrength, MinWindStrength, MaxWindStrength);
	if (FMath::IsNearlyEqual(ClampedWindStrength, WindStrength))
	{
		return WindStrength;
	}

	WindStrength = ClampedWindStrength;
	ApplyWindStrengthSetting();
	if (UGameSettingsSubsystem* Settings = UGameSettingsSubsystem::Get(this))
	{
		Settings->SetWindStrength(ClampedWindStrength);
	}

	UE_LOG(LogWorldGenerator, Log, TEXT("Wind strength set to %.2f"), WindStrength);
	return WindStrength;
}

void AWorldGenerator::QueueFullRemesh()
{
	RemeshQueue.Reset();
	RemeshQueue.Reserve(ActiveChunks.Num());

	for (const TPair<FChunkCoord, AChunkActor*>& Pair : ActiveChunks)
	{
		if (Pair.Value)
		{
			RemeshQueue.Add(Pair.Key);
		}
	}
}

void AWorldGenerator::ProcessRemeshQueue()
{
	if (RemeshQueue.Num() == 0)
	{
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator_ProcessRemeshQueue);

	const double RemeshStartSeconds = FPlatformTime::Seconds();

	int32 RemeshedCount = 0;
	while (RemeshQueue.Num() > 0 && RemeshedCount < MaxChunkRemeshesPerTick)
	{
		const FChunkCoord Coord = RemeshQueue[0];
		RemeshQueue.RemoveAt(0);

		if (AChunkActor* const* FoundChunk = ActiveChunks.Find(Coord))
		{
			if (AChunkActor* Chunk = *FoundChunk)
			{
				Chunk->UpdateMesh();
				++RemeshedCount;
			}
		}
	}

	LastFrameStats.RemeshMs += (FPlatformTime::Seconds() - RemeshStartSeconds) * 1000.0;
	LastFrameStats.ChunksRemeshed += RemeshedCount;
}

bool AWorldGenerator::IsChunkEntityTicking(const FChunkCoord& Coord) const
{
	return ChunkTickets.IsEntityTicking(Coord);
}

bool AWorldGenerator::IsWorldLocationEntityTicking(const FVector& WorldLocation) const
{
	return IsChunkEntityTicking(WorldLocationToChunkCoord(WorldLocation));
}

bool AWorldGenerator::IsWorldLocationBlockTicking(const FVector& WorldLocation) const
{
	return ChunkTickets.IsBlockTicking(WorldLocationToChunkCoord(WorldLocation));
}

EChunkDomainFlags AWorldGenerator::GetChunkDomains(const FChunkCoord& Coord) const
{
	return ChunkTickets.GetDomains(Coord);
}

int32 AWorldGenerator::GetEntityTickingChunkCount() const
{
	return ChunkTickets.GetChunkCountWithDomain(EChunkDomainFlags::EntityTicking);
}

void AWorldGenerator::UpdateChunkStreaming()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator_UpdateChunkStreaming);

	const double StreamingStartSeconds = FPlatformTime::Seconds();

	// Rebuild the player's residency/simulation tickets. The visible radius is the render
	// distance; simulation is capped by it so a simulated chunk is always streamed in.
	ChunkTickets.ClearSource(EChunkTicketSource::Player);
	if (bHasPlayerCoord)
	{
		const int32 EffectiveSimulationDistance = FMath::Max(1, FMath::Min(SimulationDistance, RenderDistance));
		const int32 EffectiveCollisionDistance = FMath::Clamp(
			FMath::Max(CollisionActiveDistance, EffectiveSimulationDistance),
			1,
			RenderDistance);

		FChunkTicket Loaded;
		Loaded.Source = EChunkTicketSource::Player;
		Loaded.OwnerId = 0;
		Loaded.Center = CurrentPlayerChunkCoord;
		Loaded.RadiusChunks = RenderDistance + 1;
		Loaded.Domains = EChunkDomainFlags::Loaded;
		ChunkTickets.SetTicket(Loaded);

		FChunkTicket Visible = Loaded;
		Visible.OwnerId = 1;
		Visible.RadiusChunks = RenderDistance;
		Visible.Domains = EChunkDomainFlags::Visible;
		ChunkTickets.SetTicket(Visible);

		FChunkTicket Simulation = Loaded;
		Simulation.OwnerId = 2;
		Simulation.RadiusChunks = EffectiveSimulationDistance;
		Simulation.Domains = EChunkDomainFlags::BlockTicking | EChunkDomainFlags::EntityTicking;
		ChunkTickets.SetTicket(Simulation);

		FChunkTicket Collision = Loaded;
		Collision.OwnerId = 3;
		Collision.RadiusChunks = EffectiveCollisionDistance;
		Collision.Domains = EChunkDomainFlags::CollisionActive;
		ChunkTickets.SetTicket(Collision);
	}

	const int32 Radius = RenderDistance;
	const int32 RadiusSq = Radius * Radius;

	// Enqueue all chunks within render distance
	for (int32 Dx = -Radius; Dx <= Radius; ++Dx)
	{
		for (int32 Dy = -Radius; Dy <= Radius; ++Dy)
		{
			if ((Dx * Dx + Dy * Dy) <= RadiusSq)
			{
				FChunkCoord Coord(CurrentPlayerChunkCoord.X + Dx, CurrentPlayerChunkCoord.Y + Dy);
				if (!ActiveChunks.Contains(Coord) && !GeneratingChunks.Contains(Coord))
				{
					GeneratingChunks.Add(Coord);
					GenerationQueue.Add(Coord);
				}
			}
		}
	}

	// Sort queue closest to player first for instant responsiveness
	const FChunkCoord PlayerCoord = CurrentPlayerChunkCoord;
	GenerationQueue.Sort([PlayerCoord](const FChunkCoord& A, const FChunkCoord& B)
	{
		const int32 DistSqA = FMath::Square(A.X - PlayerCoord.X) + FMath::Square(A.Y - PlayerCoord.Y);
		const int32 DistSqB = FMath::Square(B.X - PlayerCoord.X) + FMath::Square(B.Y - PlayerCoord.Y);
		return DistSqA < DistSqB;
	});

	// Unload chunks outside RenderDistance + 1
	const int32 UnloadDist = Radius + 1;
	const int32 UnloadDistSq = UnloadDist * UnloadDist;
	TArray<FChunkCoord> ChunksToUnload;

	for (auto& Pair : ActiveChunks)
	{
		const FChunkCoord& Coord = Pair.Key;
		const int32 DistSq = FMath::Square(Coord.X - PlayerCoord.X) + FMath::Square(Coord.Y - PlayerCoord.Y);
		if (DistSq > UnloadDistSq)
		{
			ChunksToUnload.Add(Coord);
		}
	}

	for (const FChunkCoord& Coord : ChunksToUnload)
	{
		if (AChunkActor* Chunk = ActiveChunks.FindRef(Coord))
		{
			if (IsValid(Chunk))
			{
				if (Chunk->bIsModified)
				{
					SaveChunkDelta(Chunk);
				}
				Chunk->Destroy();
			}
		}
		ActiveChunks.Remove(Coord);
	}

	LastFrameStats.StreamingMs += (FPlatformTime::Seconds() - StreamingStartSeconds) * 1000.0;
}

void AWorldGenerator::ProcessCompletedSnapshotMeshes()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator_ProcessCompletedSnapshotMeshes);

	const double BudgetStartSeconds = FPlatformTime::Seconds();
	const double BudgetMs = !bPlayerReleased
		? 12.0
		: static_cast<double>(FMath::Max(MaxGenerationTimeMs, 0.5f));
	int32 AppliedThisFrame = 0;

	for (int32 i = PendingSnapshotMeshes.Num() - 1; i >= 0; --i)
	{
		FPendingSnapshotMesh& Pending = PendingSnapshotMeshes[i];
		if (!Pending.Future.IsReady())
		{
			continue;
		}

		if (AppliedThisFrame > 0
			&& (FPlatformTime::Seconds() - BudgetStartSeconds) * 1000.0 >= BudgetMs)
		{
			break;
		}

		AChunkActor* Chunk = Pending.Chunk.Get();
		const bool bStillActive = IsValid(Chunk) && ActiveChunks.FindRef(Pending.Coord) == Chunk;

		PendingSnapshotMeshCoords.Remove(Pending.Coord);
		const bool bNeedsRelaunch = DirtySnapshotMeshCoords.Remove(Pending.Coord) > 0;

		if (!bStillActive)
		{
			// The actor this job was built for streamed out. A new chunk may own the coord now
			// and its mesh request could have coalesced into this dropped job: rebuild it here.
			if (AChunkActor* const* Live = ActiveChunks.Find(Pending.Coord))
			{
				if (IsValid(*Live))
				{
					BeginSnapshotMesh(*Live);
				}
			}
			PendingSnapshotMeshes.RemoveAt(i);
			continue;
		}

		if (bStillActive)
		{
			if (Pending.Snapshot.IsValid() && Pending.Result.IsValid())
			{
				const double MeshStartSeconds = FPlatformTime::Seconds();
				const bool bApplied = Chunk->ApplyMeshResult(
					Pending.Result->Solid,
					Pending.Result->NonSolid,
					Pending.Result->Collision,
					Pending.Result->LightSources,
					Pending.Snapshot->DataRevision);
				LastFrameStats.MeshMs += (FPlatformTime::Seconds() - MeshStartSeconds) * 1000.0;
				if (bApplied)
				{
					++AppliedThisFrame;
					if (bNeedsRelaunch)
					{
						// A neighbour changed while this job was in flight; mesh the newest data.
						BeginSnapshotMesh(Chunk);
					}
				}
				else
				{
					// The chunk changed while the worker was running. Dropping the stale mesh
					// without a replacement leaves a hole, so rebuild from the live data now.
					// This also satisfies the coalesced dirty request.
					Chunk->UpdateMesh();
				}
			}
			else
			{
				// A malformed/expired job must never leave the chunk invisible.
				Chunk->UpdateMesh();
			}
		}

		PendingSnapshotMeshes.RemoveAt(i);
	}
}

void AWorldGenerator::ProcessGenerationQueue()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator_ProcessGenerationQueue);

	// Drain completed worker passes first (budget-bounded publication on the game thread).
	ProcessCompletedTerrainGens();
	ProcessCompletedSnapshotMeshes();

	const double BudgetStartSeconds = FPlatformTime::Seconds();
	double BudgetMs = static_cast<double>(FMath::Max(MaxGenerationTimeMs, 0.5f));
	if (IsLoadingScreenActive())
	{
		// The loading widget covers the frame; spend more of it filling the render ring so
		// the player does not stare at the screen for ten seconds.
		BudgetMs = FMath::Max(BudgetMs, 12.0);
	}

	int32 LaunchedCount = 0;

	while (GenerationQueue.Num() > 0)
	{
		// Time budget for launching async work (cheap: just spawns the task).
		const double ElapsedMs = (FPlatformTime::Seconds() - BudgetStartSeconds) * 1000.0;
		if (ElapsedMs >= BudgetMs && LaunchedCount > 0)
		{
			break;
		}

		const FChunkCoord Coord = GenerationQueue[0];
		GenerationQueue.RemoveAt(0);

		// Skip if already active or queued out of range
		if (ActiveChunks.Contains(Coord))
		{
			GeneratingChunks.Remove(Coord);
			continue;
		}

		const int32 DistSq = FMath::Square(Coord.X - CurrentPlayerChunkCoord.X) + FMath::Square(Coord.Y - CurrentPlayerChunkCoord.Y);
		if (DistSq > FMath::Square(RenderDistance + 1))
		{
			GeneratingChunks.Remove(Coord);
			continue;
		}

		if (CVarAsyncGeneration.GetValueOnGameThread() != 0
			&& PendingTerrainGens.Num() >= MaxPendingTerrainGens)
		{
			// Keep the coord at the front of the queue and in GeneratingChunks; completed
			// workers drain on the next tick and free slots for the rest of the ring.
			GenerationQueue.Insert(Coord, 0);
			break;
		}

		AChunkActor* Chunk = SpawnChunk(Coord);
		if (Chunk)
		{
			ActiveChunks.Add(Coord, Chunk);

			const double GenerationStartSeconds = FPlatformTime::Seconds();
			if (IsValid(Chunk))
			{
				if (CVarAsyncGeneration.GetValueOnGameThread() != 0)
				{
					LaunchAsyncTerrainGeneration(Chunk);
				}
				else
				{
					GenerateChunkData(Chunk);
				}
			}
			LastFrameStats.GenerationMs += (FPlatformTime::Seconds() - GenerationStartSeconds) * 1000.0;

			++LaunchedCount;
		}

		GeneratingChunks.Remove(Coord);
	}
}

void AWorldGenerator::InitializeTorchLightPool()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator_InitializeTorchLightPool);

	TorchLightPool.Empty();
	TorchLightInUse.Empty();
	TorchLightPool.Reserve(MaxTorchLights);
	TorchLightInUse.Reserve(MaxTorchLights);

	for (int32 i = 0; i < MaxTorchLights; ++i)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		if (Light)
		{
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetIntensity(2500.0f);
			Light->SetAttenuationRadius(900.0f);
			Light->SetLightColor(FLinearColor(1.0f, 0.78f, 0.50f));
			Light->SetCastShadows(false);
			Light->SetVisibility(false);
			Light->RegisterComponentWithWorld(GetWorld());
			TorchLightPool.Add(Light);
			TorchLightInUse.Add(false);
		}
	}
}

UPointLightComponent* AWorldGenerator::AcquireTorchLight()
{
	for (int32 i = 0; i < TorchLightPool.Num(); ++i)
	{
		if (!TorchLightInUse[i] && TorchLightPool[i])
		{
			TorchLightInUse[i] = true;
			TorchLightPool[i]->SetVisibility(true);
			return TorchLightPool[i];
		}
	}
	return nullptr;
}

void AWorldGenerator::ReleaseTorchLight(UPointLightComponent* Light)
{
	if (!Light)
	{
		return;
	}
	for (int32 i = 0; i < TorchLightPool.Num(); ++i)
	{
		if (TorchLightPool[i] == Light)
		{
			TorchLightInUse[i] = false;
			Light->SetVisibility(false);

			return;
		}
	}
}

bool AWorldGenerator::IsLampPoweredAt(const FIntVector& LampVoxel) const
{
	if (bPowerNetworkValid)
	{
		return PoweredLamps.Contains(LampVoxel);
	}

	// Before the first rebuild (initial chunk load), keep the legacy field test so lamps do
	// not blink off while the power tick has not run yet.
	if (bGeneratorActive
		&& bGeneratorRegistered
		&& LamplighterPower::IsInPowerField(LampVoxel, GeneratorVoxel, PowerFieldRadius))
	{
		return true;
	}
	return IsBatteryPoweringLamp(LampVoxel);
}

bool AWorldGenerator::IsBatteryPoweringLamp(const FIntVector& LampVoxel) const
{
	if (bPowerNetworkValid)
	{
		return PoweredLamps.Contains(LampVoxel);
	}

	for (const TPair<FIntVector, float>& Pair : BatteryCharges)
	{
		if (Pair.Value > 0.0f
			&& LamplighterPower::IsInPowerField(
				LampVoxel, Pair.Key, LamplighterPower::BatteryPowerRadius))
		{
			return true;
		}
	}
	return false;
}

float AWorldGenerator::GetBatteryChargeAt(const FIntVector& BatteryVoxel) const
{
	if (const float* Charge = BatteryCharges.Find(BatteryVoxel))
	{
		return *Charge;
	}
	return 0.0f;
}

int32 AWorldGenerator::GetPowerLightAt(const FIntVector& Voxel) const
{
	if (!bGeneratorActive && BatteryCharges.Num() == 0)
	{
		return 0;
	}

	// Lamps are sparse and extracted on the mesh worker; iterate the cached list instead of
	// probing every voxel in the light cube.
	const int32 Radius = LamplighterPower::LampLightRadius;
	constexpr uint8 Lamp = static_cast<uint8>(EBlockType::Electric_Lamp);
	int32 BestLight = 0;
	const int32 MinChunkX = FMath::FloorToInt(static_cast<float>(Voxel.X - Radius) / CHUNK_SIZE_X);
	const int32 MaxChunkX = FMath::FloorToInt(static_cast<float>(Voxel.X + Radius) / CHUNK_SIZE_X);
	const int32 MinChunkY = FMath::FloorToInt(static_cast<float>(Voxel.Y - Radius) / CHUNK_SIZE_Y);
	const int32 MaxChunkY = FMath::FloorToInt(static_cast<float>(Voxel.Y + Radius) / CHUNK_SIZE_Y);
	for (int32 ChunkX = MinChunkX; ChunkX <= MaxChunkX; ++ChunkX)
	{
		for (int32 ChunkY = MinChunkY; ChunkY <= MaxChunkY; ++ChunkY)
		{
			const AChunkActor* Chunk = ActiveChunks.FindRef(FChunkCoord(ChunkX, ChunkY));
			if (!IsValid(Chunk))
			{
				continue;
			}
			for (const FVoxelLightSource& Source : Chunk->GetLightSources())
			{
				if (Source.BlockID != Lamp)
				{
					continue;
				}
				const FIntVector Delta = Source.Position - Voxel;
				// The previous probe covered a cube, not a sphere.
				if (FMath::Max3(FMath::Abs(Delta.X), FMath::Abs(Delta.Y), FMath::Abs(Delta.Z)) > Radius)
				{
					continue;
				}
				if (!IsLampPoweredAt(Source.Position))
				{
					continue;
				}
				BestLight = FMath::Max(
					BestLight,
					LamplighterPower::GetLampLightAt(Voxel, Source.Position));
			}
		}
	}
	return BestLight;
}

void AWorldGenerator::RebuildPowerNetwork()
{
	PoweredCables.Reset();
	NetworkPoweredLamps.Reset();
	PoweredLamps.Reset();
	ShedLamps.Reset();
	GeneratorLoadEU = 0.0f;
	GeneratorSurplusEU = 0.0f;
	BatteryChargeRateEU.Reset();
	BatteryDischargeRateEU.Reset();

	constexpr uint8 Cable = static_cast<uint8>(EBlockType::Cable);
	constexpr uint8 Lamp = static_cast<uint8>(EBlockType::Electric_Lamp);
	constexpr uint8 Battery = static_cast<uint8>(EBlockType::Battery);

	TSet<FIntVector> Cables;
	TSet<FIntVector> Lamps;
	TSet<FIntVector> BatteryVoxels;
	for (const TPair<FChunkCoord, AChunkActor*>& ChunkPair : ActiveChunks)
	{
		const AChunkActor* Chunk = ChunkPair.Value;
		if (!IsValid(Chunk))
		{
			continue;
		}
		for (const FVoxelLightSource& Source : Chunk->GetLightSources())
		{
			if (Source.BlockID == Cable)
			{
				Cables.Add(Source.Position);
			}
			else if (Source.BlockID == Lamp)
			{
				Lamps.Add(Source.Position);
			}
			else if (Source.BlockID == Battery)
			{
				BatteryVoxels.Add(Source.Position);
			}
		}
	}

	static const FIntVector Directions[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1),
	};

	auto VoxelLess = [](const FIntVector& A, const FIntVector& B)
	{
		if (A.X != B.X)
		{
			return A.X < B.X;
		}
		if (A.Y != B.Y)
		{
			return A.Y < B.Y;
		}
		return A.Z < B.Z;
	};

	auto IsAdjacentToCables = [](
		const FIntVector& Voxel, const TSet<FIntVector>& CableSet)
	{
		for (const FIntVector& Direction : Directions)
		{
			if (CableSet.Contains(Voxel + Direction))
			{
				return true;
			}
		}
		return false;
	};

	TArray<FIntVector> SortedLamps = Lamps.Array();
	SortedLamps.Sort(VoxelLess);

	TArray<FIntVector> SortedBatteries = BatteryVoxels.Array();
	SortedBatteries.Sort(VoxelLess);

	const bool bGeneratorOn = bGeneratorActive && bGeneratorRegistered;

	// Debug/visual cable state: any cable reachable from the generator or a charged battery.
	{
		TArray<FIntVector> Sources;
		if (bGeneratorOn)
		{
			Sources.Add(GeneratorVoxel);
		}
		for (const FIntVector& BatteryVoxel : SortedBatteries)
		{
			if (BatteryCharges.FindRef(BatteryVoxel) > 0.0f)
			{
				Sources.Add(BatteryVoxel);
			}
		}
		LamplighterPower::FloodPoweredCables(Cables, Sources, PoweredCables);
	}

	TSet<FIntVector> GeneratorCables;
	if (bGeneratorOn)
	{
		TArray<FIntVector> Source;
		Source.Add(GeneratorVoxel);
		LamplighterPower::FloodPoweredCables(Cables, Source, GeneratorCables);
	}

	struct FBatteryNode
	{
		FIntVector Voxel = FIntVector::ZeroValue;
		float Charge = 0.0f;
		float RemainingSupplyEU = 0.0f;
		TSet<FIntVector> Cables;
		bool bGeneratorReachable = false;
	};

	TArray<FBatteryNode> BatteryNodes;
	BatteryNodes.Reserve(SortedBatteries.Num());
	for (const FIntVector& BatteryVoxel : SortedBatteries)
	{
		FBatteryNode& Node = BatteryNodes.AddDefaulted_GetRef();
		Node.Voxel = BatteryVoxel;
		Node.Charge = BatteryCharges.FindRef(BatteryVoxel);
		Node.RemainingSupplyEU = FMath::Min(
			Node.Charge, LamplighterPower::BatteryDischargeLimitEUPerSecond);
		Node.bGeneratorReachable = bGeneratorOn
			&& (LamplighterPower::IsInPowerField(
					BatteryVoxel, GeneratorVoxel, PowerFieldRadius)
				|| IsAdjacentToCables(BatteryVoxel, GeneratorCables));
		if (Node.Charge > 0.0f)
		{
			TArray<FIntVector> Source;
			Source.Add(BatteryVoxel);
			LamplighterPower::FloodPoweredCables(Cables, Source, Node.Cables);
		}
	}

	// Discharge priority: fullest batteries first, voxel order as the deterministic tie-break.
	TArray<int32> BatteryOrder;
	BatteryOrder.Reserve(BatteryNodes.Num());
	for (int32 Index = 0; Index < BatteryNodes.Num(); ++Index)
	{
		BatteryOrder.Add(Index);
	}
	BatteryOrder.Sort([&BatteryNodes, &VoxelLess](const int32 A, const int32 B)
	{
		const FBatteryNode& NodeA = BatteryNodes[A];
		const FBatteryNode& NodeB = BatteryNodes[B];
		if (NodeA.Charge != NodeB.Charge)
		{
			return NodeA.Charge > NodeB.Charge;
		}
		return VoxelLess(NodeA.Voxel, NodeB.Voxel);
	});

	// Source priority: the generator covers its reachable lamps first; charged batteries
	// cover the rest; lamps beyond the combined budget are shed in voxel order.
	float GeneratorBudgetEU = bGeneratorOn
		? LamplighterPower::GeneratorOutputEUPerSecond
		: 0.0f;
	constexpr float DrawEU = LamplighterPower::LampDrawEUPerSecond;

	for (const FIntVector& LampVoxel : SortedLamps)
	{
		const bool bGeneratorReachable = bGeneratorOn
			&& (LamplighterPower::IsInPowerField(
					LampVoxel, GeneratorVoxel, PowerFieldRadius)
				|| IsAdjacentToCables(LampVoxel, GeneratorCables));
		if (bGeneratorReachable
			&& GeneratorBudgetEU + KINDA_SMALL_NUMBER >= DrawEU)
		{
			GeneratorBudgetEU -= DrawEU;
			PoweredLamps.Add(LampVoxel);
			continue;
		}

		bool bSupplied = false;
		for (const int32 Index : BatteryOrder)
		{
			FBatteryNode& Node = BatteryNodes[Index];
			if (Node.RemainingSupplyEU + KINDA_SMALL_NUMBER < DrawEU)
			{
				continue;
			}
			const bool bBatteryReachable = LamplighterPower::IsInPowerField(
					LampVoxel, Node.Voxel, LamplighterPower::BatteryPowerRadius)
				|| IsAdjacentToCables(LampVoxel, Node.Cables);
			if (!bBatteryReachable)
			{
				continue;
			}

			Node.RemainingSupplyEU -= DrawEU;
			BatteryDischargeRateEU.FindOrAdd(Node.Voxel) += DrawEU;
			PoweredLamps.Add(LampVoxel);
			bSupplied = true;
			break;
		}

		if (!bSupplied)
		{
			ShedLamps.Add(LampVoxel);
		}
	}

	if (bGeneratorOn)
	{
		GeneratorLoadEU = LamplighterPower::GeneratorOutputEUPerSecond - GeneratorBudgetEU;
		GeneratorSurplusEU = FMath::Max(0.0f, GeneratorBudgetEU);
	}

	// Report only lamps the allocation actually supplies as network-powered.
	for (const FIntVector& CablePosition : PoweredCables)
	{
		for (const FIntVector& Direction : Directions)
		{
			const FIntVector Neighbor = CablePosition + Direction;
			if (PoweredLamps.Contains(Neighbor))
			{
				NetworkPoweredLamps.Add(Neighbor);
			}
		}
	}

	// Surplus charges generator-reachable batteries evenly, capped per battery.
	if (GeneratorSurplusEU > 0.0f)
	{
		TArray<int32> Charging;
		for (int32 Index = 0; Index < BatteryNodes.Num(); ++Index)
		{
			if (BatteryNodes[Index].bGeneratorReachable)
			{
				Charging.Add(Index);
			}
		}
		if (Charging.Num() > 0)
		{
			const float Share = FMath::Min(
				LamplighterPower::BatteryChargePerSecond,
				GeneratorSurplusEU / static_cast<float>(Charging.Num()));
			if (Share > 0.0f)
			{
				for (const int32 Index : Charging)
				{
					BatteryChargeRateEU.Add(BatteryNodes[Index].Voxel, Share);
				}
			}
		}
	}

	bPowerNetworkValid = true;
}

void AWorldGenerator::TickBatteries(const float DeltaSeconds)
{
	if (DeltaSeconds <= 0.0f)
	{
		return;
	}

	constexpr uint8 Battery = static_cast<uint8>(EBlockType::Battery);
	TSet<FIntVector> Seen;
	bool bPowerStateChanged = false;

	for (const TPair<FChunkCoord, AChunkActor*>& ChunkPair : ActiveChunks)
	{
		const AChunkActor* Chunk = ChunkPair.Value;
		if (!IsValid(Chunk))
		{
			continue;
		}
		for (const FVoxelLightSource& Source : Chunk->GetLightSources())
		{
			if (Source.BlockID != Battery)
			{
				continue;
			}

			Seen.Add(Source.Position);
			float& Charge = BatteryCharges.FindOrAdd(Source.Position);

			// RebuildPowerNetwork allocated the actual EU flow: surplus charges only
			// generator-reachable batteries; every supplied lamp draws from its battery.
			const float ChargeRate = BatteryChargeRateEU.FindRef(Source.Position);
			const float DischargeRate = BatteryDischargeRateEU.FindRef(Source.Position);
			const bool bCharging = ChargeRate > 0.0f;
			const bool bDischarging = !bCharging && DischargeRate > 0.0f;

			const bool bWasOn = Charge > 0.0f;
			Charge = LamplighterPower::TickBatteryCharge(
				Charge,
				DeltaSeconds,
				bCharging,
				bDischarging,
				LamplighterPower::BatteryCapacityEU,
				bCharging ? ChargeRate : LamplighterPower::BatteryChargePerSecond,
				bDischarging ? DischargeRate : LamplighterPower::BatteryDischargePerSecond);
			const bool bIsOn = Charge > 0.0f;
			if (bWasOn != bIsOn)
			{
				bPowerStateChanged = true;
			}
		}
	}

	for (auto It = BatteryCharges.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			if (It.Value() > 0.0f)
			{
				bPowerStateChanged = true;
			}
			It.RemoveCurrent();
		}
	}

	if (bPowerStateChanged)
	{
		bPowerStateDirty = true;
	}
}

bool AWorldGenerator::HasNearbyTorch(const FIntVector& Voxel, const int32 RadiusBlocks) const
{
	if (RadiusBlocks <= 0)
	{
		return false;
	}

	constexpr uint8 Torch = static_cast<uint8>(EBlockType::Torch);
	const int32 MinChunkX = FMath::FloorToInt(static_cast<float>(Voxel.X - RadiusBlocks) / CHUNK_SIZE_X);
	const int32 MaxChunkX = FMath::FloorToInt(static_cast<float>(Voxel.X + RadiusBlocks) / CHUNK_SIZE_X);
	const int32 MinChunkY = FMath::FloorToInt(static_cast<float>(Voxel.Y - RadiusBlocks) / CHUNK_SIZE_Y);
	const int32 MaxChunkY = FMath::FloorToInt(static_cast<float>(Voxel.Y + RadiusBlocks) / CHUNK_SIZE_Y);
	for (int32 ChunkX = MinChunkX; ChunkX <= MaxChunkX; ++ChunkX)
	{
		for (int32 ChunkY = MinChunkY; ChunkY <= MaxChunkY; ++ChunkY)
		{
			const AChunkActor* Chunk = ActiveChunks.FindRef(FChunkCoord(ChunkX, ChunkY));
			if (IsValid(Chunk) && Chunk->HasLightSourceNear(Voxel, RadiusBlocks, Torch))
			{
				return true;
			}
		}
	}
	return false;
}

bool AWorldGenerator::IsVoxelSkyExposed(const FIntVector& Voxel) const
{
	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(Voxel.X) / CHUNK_SIZE_X);
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(Voxel.Y) / CHUNK_SIZE_Y);
	const AChunkActor* Chunk = ActiveChunks.FindRef(FChunkCoord(ChunkX, ChunkY));
	if (!IsValid(Chunk))
	{
		return true;
	}
	return Chunk->IsSkyExposedAbove(
		Voxel.X - ChunkX * CHUNK_SIZE_X,
		Voxel.Y - ChunkY * CHUNK_SIZE_Y,
		Voxel.Z);
}

void AWorldGenerator::DebugBuildPowerNetwork(
	const int32 ExtraLamps,
	const float InitialBatteryChargeEU)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		UE_LOG(LogWorldGenerator, Warning, TEXT("Power debug network: no pawn."));
		return;
	}

	FVector Location = Pawn->GetActorLocation();
	int32 PX = 0;
	int32 PY = 0;
	int32 PZ = 0;
	WorldLocationToVoxelCoord(Location, PX, PY, PZ);

	const FIntVector Base(PX + 3, PY, PZ - 1);
	constexpr uint8 GeneratorID = static_cast<uint8>(EBlockType::Generator);
	constexpr uint8 CableID = static_cast<uint8>(EBlockType::Cable);
	constexpr uint8 LampID = static_cast<uint8>(EBlockType::Electric_Lamp);
	constexpr uint8 BatteryID = static_cast<uint8>(EBlockType::Battery);
	constexpr uint8 CoalID = static_cast<uint8>(EBlockType::Coal_Ore);

	DebugPowerOriginalBlocks.Reset();
	auto RememberAndSet = [this](const FIntVector& Voxel, const uint8 BlockID)
	{
		uint8 Original = 0;
		GetVoxelAt(Voxel.X, Voxel.Y, Voxel.Z, Original);
		DebugPowerOriginalBlocks.Add(TPair<FIntVector, uint8>(Voxel, Original));
		SetBlockSilently(Voxel, BlockID);
	};

	RememberAndSet(Base, GeneratorID);
	RememberAndSet(Base + FIntVector(1, 0, 0), CableID);
	RememberAndSet(Base + FIntVector(2, 0, 0), CableID);
	RememberAndSet(Base + FIntVector(3, 0, 0), LampID);
	// Battery adjacent to the first cable (not diagonal) and inside the generator field, so it
	// both charges and can feed the cable network after the generator goes offline.
	RememberAndSet(Base + FIntVector(1, -1, 0), BatteryID);
	RememberAndSet(Base + FIntVector(1, 0, 1), CoalID);

	// Extra lamps hang off the second cable for the EU shedding run.
	const FIntVector ExtraOffsets[] = {
		FIntVector(2, 1, 0),
		FIntVector(2, -1, 0),
		FIntVector(2, 0, 1),
		FIntVector(2, 0, -1),
	};
	const int32 ExtraCount = FMath::Clamp(
		ExtraLamps, 0, static_cast<int32>(UE_ARRAY_COUNT(ExtraOffsets)));
	for (int32 Index = 0; Index < ExtraCount; ++Index)
	{
		RememberAndSet(Base + ExtraOffsets[Index], LampID);
	}

	GeneratorVoxel = Base;
	bGeneratorRegistered = true;
	bGeneratorScanDone = true;
	bPowerStateDirty = true;
	DebugLampVoxel = Base + FIntVector(3, 0, 0);
	DebugBatteryVoxel = Base + FIntVector(1, -1, 0);
	if (InitialBatteryChargeEU > 0.0f)
	{
		BatteryCharges.FindOrAdd(DebugBatteryVoxel) = FMath::Clamp(
			InitialBatteryChargeEU,
			0.0f,
			LamplighterPower::BatteryCapacityEU);
	}
	UE_LOG(LogWorldGenerator, Display,
		TEXT("Power debug network at (%d,%d,%d): cables (%d,%d,%d)/(%d,%d,%d), lamp (%d,%d,%d), %d extra lamp(s), battery (%d,%d,%d) charge %.1f."),
		Base.X, Base.Y, Base.Z,
		Base.X + 1, Base.Y, Base.Z,
		Base.X + 2, Base.Y, Base.Z,
		DebugLampVoxel.X, DebugLampVoxel.Y, DebugLampVoxel.Z,
		ExtraCount,
		DebugBatteryVoxel.X, DebugBatteryVoxel.Y, DebugBatteryVoxel.Z,
		GetBatteryChargeAt(DebugBatteryVoxel));
}

void AWorldGenerator::DebugReportPowerNetwork() const
{
	UE_LOG(LogWorldGenerator, Display,
		TEXT("Power report: generator=%d burn=%.1f outputEU=%.1f loadEU=%.1f surplusEU=%.1f poweredCables=%d networkLamps=%d poweredLamps=%d shedLamps=%d lamp=%d battery=%.1f chargeEU=%.1f dischargeEU=%.1f."),
		bGeneratorActive ? 1 : 0,
		GeneratorBurnRemaining,
		bGeneratorActive ? LamplighterPower::GeneratorOutputEUPerSecond : 0.0f,
		GeneratorLoadEU,
		GeneratorSurplusEU,
		PoweredCables.Num(),
		NetworkPoweredLamps.Num(),
		PoweredLamps.Num(),
		ShedLamps.Num(),
		IsLampPoweredAt(DebugLampVoxel) ? 1 : 0,
		GetBatteryChargeAt(DebugBatteryVoxel),
		BatteryChargeRateEU.FindRef(DebugBatteryVoxel),
		BatteryDischargeRateEU.FindRef(DebugBatteryVoxel));
}

void AWorldGenerator::DebugStopGenerator()
{
	if (bGeneratorRegistered)
	{
		for (int32 Dz = -1; Dz <= 1; ++Dz)
		{
			for (int32 Dy = -1; Dy <= 1; ++Dy)
			{
				for (int32 Dx = -1; Dx <= 1; ++Dx)
				{
					const FIntVector Voxel = GeneratorVoxel + FIntVector(Dx, Dy, Dz);
					uint8 BlockID = 0;
					if (GetVoxelAt(Voxel.X, Voxel.Y, Voxel.Z, BlockID)
						&& BlockID == static_cast<uint8>(EBlockType::Coal_Ore))
					{
						SetBlockSilently(Voxel, static_cast<uint8>(EBlockType::Air));
					}
				}
			}
		}
	}

	bGeneratorActive = false;
	GeneratorBurnRemaining = 0.0f;
	bPowerStateDirty = true;
	UE_LOG(LogWorldGenerator, Display, TEXT("Power debug: generator forced offline and coal removed."));
}

void AWorldGenerator::DebugRemovePowerNetwork()
{
	for (const TPair<FIntVector, uint8>& Saved : DebugPowerOriginalBlocks)
	{
		SetBlockSilently(Saved.Key, Saved.Value);
	}
	DebugPowerOriginalBlocks.Reset();

	BatteryCharges.Reset();
	PoweredCables.Reset();
	NetworkPoweredLamps.Reset();
	PoweredLamps.Reset();
	ShedLamps.Reset();
	BatteryChargeRateEU.Reset();
	BatteryDischargeRateEU.Reset();
	GeneratorLoadEU = 0.0f;
	GeneratorSurplusEU = 0.0f;
	bPowerNetworkValid = false;
	GeneratorVoxel = FIntVector(-1, -1, -1);
	bGeneratorRegistered = false;
	bGeneratorActive = false;
	GeneratorBurnRemaining = 0.0f;
	bPowerStateDirty = true;
	UE_LOG(LogWorldGenerator, Display, TEXT("Power debug network removed; original blocks restored."));
}

int32 AWorldGenerator::PurgePowerTestNetwork()
{
	// Debug network near the fixed benchmark pose (200,200,7898) cm. The EU shedding variant
	// adds lamps around the second cable, so scan a small volume instead of a fixed list.
	const FIntVector Base(5, 2, 77);

	const uint8 DebugIDs[] = {
		static_cast<uint8>(EBlockType::Generator),
		static_cast<uint8>(EBlockType::Cable),
		static_cast<uint8>(EBlockType::Electric_Lamp),
		static_cast<uint8>(EBlockType::Battery),
	};

	int32 Removed = 0;
	auto IsDebugBlock = [&DebugIDs](const uint8 BlockID)
	{
		for (const uint8 DebugID : DebugIDs)
		{
			if (BlockID == DebugID)
			{
				return true;
			}
		}
		return false;
	};

	for (int32 Dx = 0; Dx <= 3; ++Dx)
	{
		for (int32 Dy = -2; Dy <= 2; ++Dy)
		{
			for (int32 Dz = -2; Dz <= 2; ++Dz)
			{
				const FIntVector Voxel = Base + FIntVector(Dx, Dy, Dz);
				uint8 BlockID = 0;
				if (GetVoxelAt(Voxel.X, Voxel.Y, Voxel.Z, BlockID) && IsDebugBlock(BlockID))
				{
					// Restore a ground-like block instead of leaving a hole in the spawn surface.
					if (SetBlockSilently(Voxel, static_cast<uint8>(EBlockType::Dirt)))
					{
						++Removed;
					}
				}
			}
		}
	}

	// The debug kit drops one coal block next to the generator; remove any leftovers.
	for (int32 Dx = -1; Dx <= 1; ++Dx)
	{
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dz = -1; Dz <= 1; ++Dz)
			{
				const FIntVector Voxel = Base + FIntVector(Dx, Dy, Dz);
				uint8 CoalBlockID = 0;
				if (GetVoxelAt(Voxel.X, Voxel.Y, Voxel.Z, CoalBlockID)
					&& CoalBlockID == static_cast<uint8>(EBlockType::Coal_Ore))
				{
					if (SetBlockSilently(Voxel, static_cast<uint8>(EBlockType::Air)))
					{
						++Removed;
					}
				}
			}
		}
	}

	BatteryCharges.Reset();
	PoweredCables.Reset();
	NetworkPoweredLamps.Reset();
	PoweredLamps.Reset();
	ShedLamps.Reset();
	BatteryChargeRateEU.Reset();
	BatteryDischargeRateEU.Reset();
	GeneratorLoadEU = 0.0f;
	GeneratorSurplusEU = 0.0f;
	bPowerNetworkValid = false;
	if (bGeneratorRegistered
		&& GeneratorVoxel.X == 5 && GeneratorVoxel.Y == 2 && GeneratorVoxel.Z == 77)
	{
		GeneratorVoxel = FIntVector(-1, -1, -1);
		bGeneratorRegistered = false;
		bGeneratorActive = false;
		GeneratorBurnRemaining = 0.0f;
	}
	bPowerStateDirty = true;

	UE_LOG(LogWorldGenerator, Display,
		TEXT("Power test network purge: removed %d block(s); generator/cables/lamp/batteries cleared."),
		Removed);
	return Removed;
}

int32 AWorldGenerator::PurgePlacedTables()
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return 0;
	}

	int32 PX = 0, PY = 0, PZ = 0;
	WorldLocationToVoxelCoord(Pawn->GetActorLocation(), PX, PY, PZ);

	int32 Removed = 0;
	for (int32 Dz = -4; Dz <= 4; ++Dz)
	{
		for (int32 Dy = -8; Dy <= 8; ++Dy)
		{
			for (int32 Dx = -8; Dx <= 8; ++Dx)
			{
				const FIntVector Voxel(PX + Dx, PY + Dy, PZ + Dz);
				uint8 BlockID = 0;
				if (GetVoxelAt(Voxel.X, Voxel.Y, Voxel.Z, BlockID)
					&& BlockID == static_cast<uint8>(EBlockType::Crafting_Table))
				{
					if (SetBlockSilently(Voxel, static_cast<uint8>(EBlockType::Air)))
					{
						++Removed;
					}
				}
			}
		}
	}
	UE_LOG(LogWorldGenerator, Display,
		TEXT("Crafting-table purge: removed %d block(s) near the player."), Removed);
	return Removed;
}

void AWorldGenerator::GivePowerKit(
	const int32 Generators,
	const int32 Lamps,
	const int32 Coal,
	const int32 Batteries,
	const int32 Cables)
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		UE_LOG(LogWorldGenerator, Warning, TEXT("Power kit requested without a local player."));
		return;
	}

	int32 Remaining = 0;
	UQuickSlotsInventorySystem::TryAddItemToPlayerInventory(
		Player, static_cast<uint8>(EBlockType::Generator), FMath::Max(0, Generators), Remaining);
	UQuickSlotsInventorySystem::TryAddItemToPlayerInventory(
		Player, static_cast<uint8>(EBlockType::Electric_Lamp), FMath::Max(0, Lamps), Remaining);
	UQuickSlotsInventorySystem::TryAddItemToPlayerInventory(
		Player, static_cast<uint8>(EBlockType::Coal_Ore), FMath::Max(0, Coal), Remaining);
	UQuickSlotsInventorySystem::TryAddItemToPlayerInventory(
		Player, static_cast<uint8>(EBlockType::Battery), FMath::Max(0, Batteries), Remaining);
	UQuickSlotsInventorySystem::TryAddItemToPlayerInventory(
		Player, static_cast<uint8>(EBlockType::Cable), FMath::Max(0, Cables), Remaining);

	UE_LOG(LogWorldGenerator, Log,
		TEXT("Power kit: %d generator(s), %d lamp(s), %d coal, %d batter(ies), %d cable(s)."),
		Generators, Lamps, Coal, Batteries, Cables);
}

void AWorldGenerator::TickPower(const float DeltaTime)
{
	PowerTickAccumulator += FMath::Max(0.0f, DeltaTime);
	if (PowerTickAccumulator < 1.0f && !bPowerStateDirty)
	{
		return;
	}

	const float Step = PowerTickAccumulator;
	PowerTickAccumulator = 0.0f;

	if (!bGeneratorRegistered && !bGeneratorScanDone)
	{
		FindGeneratorVoxel();
	}

	if (bGeneratorRegistered)
	{
		uint8 BlockID = 0;
		const bool bGeneratorExists = GetVoxelAt(
			GeneratorVoxel.X, GeneratorVoxel.Y, GeneratorVoxel.Z, BlockID)
			&& BlockID == static_cast<uint8>(EBlockType::Generator);
		if (!bGeneratorExists)
		{
			GeneratorVoxel = FIntVector(-1, -1, -1);
			bGeneratorRegistered = false;
			bGeneratorActive = false;
			GeneratorBurnRemaining = 0.0f;
			bGeneratorScanDone = true;
			bPowerStateDirty = true;
		}
		else
		{
			const bool bWasActive = bGeneratorActive;
			const bool bFuelAvailable = HasCoalNearGenerator();
			const FGeneratorTickResult Result = LamplighterPower::TickGenerator(
				bGeneratorActive,
				GeneratorBurnRemaining,
				Step,
				bFuelAvailable,
				GeneratorBurnSeconds);

			if (Result.bConsumeFuel && !ConsumeCoalNearGenerator())
			{
				// The coal disappeared between the scan and the consumption (player or save).
				bGeneratorActive = false;
				GeneratorBurnRemaining = 0.0f;
			}
			else
			{
				bGeneratorActive = Result.bActive;
				GeneratorBurnRemaining = Result.BurnRemaining;
			}

			if (bWasActive != bGeneratorActive)
			{
				bPowerStateDirty = true;
				UE_LOG(LogWorldGenerator, Log,
					TEXT("Generator at (%d, %d, %d) %s (burn %.1fs)."),
					GeneratorVoxel.X, GeneratorVoxel.Y, GeneratorVoxel.Z,
					bGeneratorActive ? TEXT("online") : TEXT("offline"),
					GeneratorBurnRemaining);
			}
		}
	}

	// Rebuild allocates EU flow from the current charges; TickBatteries applies the resulting
	// charge/discharge rates, and the second pass reflects the new charges for the light query.
	RebuildPowerNetwork();
	TickBatteries(Step);
	RebuildPowerNetwork();

	if (bPowerStateDirty)
	{
		RefreshPowerLights();
		bPowerStateDirty = false;
	}
}

void AWorldGenerator::FindGeneratorVoxel()
{
	bGeneratorScanDone = true;
	for (const TPair<FChunkCoord, AChunkActor*>& Pair : ActiveChunks)
	{
		AChunkActor* Chunk = Pair.Value;
		if (!Chunk)
		{
			continue;
		}
		for (int32 Z = 0; Z < Chunk->ChunkHeight; ++Z)
		{
			for (int32 Y = 0; Y < CHUNK_SIZE_Y; ++Y)
			{
				for (int32 X = 0; X < CHUNK_SIZE_X; ++X)
				{
					if (Chunk->GetBlock(X, Y, Z) == static_cast<uint8>(EBlockType::Generator))
					{
						GeneratorVoxel = FIntVector(
							Pair.Key.X * CHUNK_SIZE_X + X,
							Pair.Key.Y * CHUNK_SIZE_Y + Y,
							Z);
						bGeneratorRegistered = true;
						bPowerStateDirty = true;
						UE_LOG(LogWorldGenerator, Log,
							TEXT("Registered generator at (%d, %d, %d)."),
							GeneratorVoxel.X, GeneratorVoxel.Y, GeneratorVoxel.Z);
						return;
					}
				}
			}
		}
	}
}

bool AWorldGenerator::HasCoalNearGenerator() const
{
	if (!bGeneratorRegistered)
	{
		return false;
	}
	for (int32 Dz = -1; Dz <= 1; ++Dz)
	{
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				if (Dx == 0 && Dy == 0 && Dz == 0)
				{
					continue;
				}
				uint8 BlockID = 0;
				if (GetVoxelAt(
					GeneratorVoxel.X + Dx,
					GeneratorVoxel.Y + Dy,
					GeneratorVoxel.Z + Dz,
					BlockID)
					&& BlockID == static_cast<uint8>(EBlockType::Coal_Ore))
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool AWorldGenerator::ConsumeCoalNearGenerator()
{
	if (!bGeneratorRegistered)
	{
		return false;
	}
	for (int32 Dz = -1; Dz <= 1; ++Dz)
	{
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				if (Dx == 0 && Dy == 0 && Dz == 0)
				{
					continue;
				}
				const FIntVector FuelVoxel(
					GeneratorVoxel.X + Dx,
					GeneratorVoxel.Y + Dy,
					GeneratorVoxel.Z + Dz);
				uint8 BlockID = 0;
				if (GetVoxelAt(FuelVoxel.X, FuelVoxel.Y, FuelVoxel.Z, BlockID)
					&& BlockID == static_cast<uint8>(EBlockType::Coal_Ore)
					&& SetBlockSilently(FuelVoxel, static_cast<uint8>(EBlockType::Air)))
				{
					UE_LOG(LogWorldGenerator, Log,
						TEXT("Generator consumed coal at (%d, %d, %d)."),
						FuelVoxel.X, FuelVoxel.Y, FuelVoxel.Z);
					return true;
				}
			}
		}
	}
	return false;
}

bool AWorldGenerator::SetBlockSilently(const FIntVector& Voxel, const uint8 BlockID)
{
	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(Voxel.X) / CHUNK_SIZE_X);
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(Voxel.Y) / CHUNK_SIZE_Y);
	const FChunkCoord Coord(ChunkX, ChunkY);
	AChunkActor* const* FoundChunk = ActiveChunks.Find(Coord);
	if (!FoundChunk || !*FoundChunk || Voxel.Z < 0 || Voxel.Z >= ChunkHeight)
	{
		return false;
	}

	const int32 LocalX = Voxel.X - ChunkX * CHUNK_SIZE_X;
	const int32 LocalY = Voxel.Y - ChunkY * CHUNK_SIZE_Y;
	(*FoundChunk)->SetBlock(LocalX, LocalY, Voxel.Z, BlockID);
	(*FoundChunk)->UpdateMesh();
	RemeshVoxelNeighbourhood(Voxel);
	SaveChunkDelta(*FoundChunk);
	return true;
}

void AWorldGenerator::RefreshPowerLights()
{
	for (const TPair<FChunkCoord, AChunkActor*>& Pair : ActiveChunks)
	{
		if (Pair.Value)
		{
			Pair.Value->RefreshLightSources();
		}
	}
}

AChunkActor* AWorldGenerator::SpawnChunk(const FChunkCoord& Coord)
{
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const FVector SpawnLoc(
		static_cast<float>(Coord.X * CHUNK_SIZE_X) * BlockScale,
		static_cast<float>(Coord.Y * CHUNK_SIZE_Y) * BlockScale,
		0.0f
	);

	UClass* ClassToSpawn = ChunkActorClass ? ChunkActorClass.Get() : AChunkActor::StaticClass();
	AChunkActor* Chunk = GetWorld()->SpawnActor<AChunkActor>(ClassToSpawn, SpawnLoc, FRotator::ZeroRotator, SpawnParams);
	if (Chunk)
	{
		Chunk->InitializeChunk(Coord, ChunkHeight, BlockScale, this);
		if (TerrainMaterial)
		{
			Chunk->SetMaterial(TerrainMaterial);
		}
	}
	return Chunk;
}

void AWorldGenerator::UpdateNeighborChunkMeshes(const FChunkCoord& CenterCoord, const bool bQueueOnly)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator_UpdateNeighborChunkMeshes);

	AChunkActor* const* CenterFound = ActiveChunks.Find(CenterCoord);
	if (!CenterFound || !*CenterFound)
	{
		return;
	}
	AChunkActor* CenterChunk = *CenterFound;

	// Only remesh a neighbour when the freshly generated chunk has non-air blocks
	// touching the shared border: otherwise the neighbour's faces were already
	// correct (the centre was treated as air) and the remesh is pure waste.
	struct FBorderCheck
	{
		int32 Dx;
		int32 Dy;
		int32 BorderX; // column in the centre chunk to inspect
		int32 BorderY;
		bool bInspectX;
	};
	const FBorderCheck Checks[] = {
		{ +1,  0, CHUNK_SIZE_X - 1, -1, true  }, // neighbour +X  -> centre's +X face
		{ -1,  0, 0,               -1, true  }, // neighbour -X  -> centre's -X face
		{  0, +1, -1, CHUNK_SIZE_Y - 1, false }, // neighbour +Y  -> centre's +Y face
		{  0, -1, -1, 0,               false }, // neighbour -Y  -> centre's -Y face
	};

	for (const FBorderCheck& Check : Checks)
	{
		FChunkCoord NeighborCoord(CenterCoord.X + Check.Dx, CenterCoord.Y + Check.Dy);
		AChunkActor* const* Found = ActiveChunks.Find(NeighborCoord);
		if (!Found || !*Found)
		{
			continue;
		}

		bool bHasNonAirBorder = false;
		if (Check.bInspectX)
		{
			for (int32 Y = 0; Y < CHUNK_SIZE_Y && !bHasNonAirBorder; ++Y)
			{
				for (int32 Z = 0; Z < CenterChunk->ChunkHeight && !bHasNonAirBorder; ++Z)
				{
					if (CenterChunk->GetBlock(Check.BorderX, Y, Z) != 0)
					{
						bHasNonAirBorder = true;
					}
				}
			}
		}
		else
		{
			for (int32 X = 0; X < CHUNK_SIZE_X && !bHasNonAirBorder; ++X)
			{
				for (int32 Z = 0; Z < CenterChunk->ChunkHeight && !bHasNonAirBorder; ++Z)
				{
					if (CenterChunk->GetBlock(X, Check.BorderY, Z) != 0)
					{
						bHasNonAirBorder = true;
					}
				}
			}
		}

		// A neighbour without published data has nothing to mesh yet; its own publication will
		// request the seam remesh. Meshing it now would capture air and later force a
		// synchronous rebuild when its data arrives.
		if (bHasNonAirBorder && (*Found)->HasGeneratedData())
		{
			if (bQueueOnly)
			{
				// Initial load: collect once, drain after the ring exists. Remeshing inline for
				// every newly generated chunk would rebuild the same neighbours repeatedly.
				QueueNeighborRemesh(NeighborCoord);
			}
			else
			{
				// Gameplay: remesh inline so a seam never opens for a frame.
				BeginSnapshotMesh(*Found);
			}
		}
	}
}

void AWorldGenerator::QueueNeighborRemesh(const FChunkCoord& Coord)
{
	if (PendingNeighborRemeshSet.Contains(Coord))
	{
		return;
	}
	PendingNeighborRemeshSet.Add(Coord);
	PendingNeighborRemeshes.Add(Coord);
}

void AWorldGenerator::BeginSnapshotMesh(AChunkActor* Chunk)
{
	if (!IsValid(Chunk) || !Chunk->HasGeneratedData())
	{
		return;
	}

	if (CVarAsyncSnapshotMesh.GetValueOnGameThread() == 0)
	{
		Chunk->UpdateMesh();
		return;
	}

	const FChunkCoord Coord = Chunk->ChunkCoord;
	if (PendingSnapshotMeshCoords.Contains(Coord))
	{
		// The in-flight job captured an older revision. Rebuild once it lands instead of
		// launching a second worker for the same chunk.
		DirtySnapshotMeshCoords.Add(Coord);
		return;
	}
	PendingSnapshotMeshCoords.Add(Coord);

	TSharedPtr<FVoxelChunkSnapshot> Snapshot =
		MakeShared<FVoxelChunkSnapshot>(Chunk->BuildMeshSnapshot());
	TSharedPtr<FVoxelMeshResult> Result = MakeShared<FVoxelMeshResult>();

	FPendingSnapshotMesh Pending;
	Pending.Coord = Coord;
	Pending.Chunk = Chunk;
	Pending.Snapshot = Snapshot;
	Pending.Result = Result;
	Pending.Future = Async(EAsyncExecution::ThreadPool,
		[Snapshot, Result]()
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator_SnapshotMeshWorker);
			FVoxelMesher::Generate(*Snapshot, Result->Solid, Result->NonSolid);
			FVoxelCollisionMesher::Generate(*Snapshot, Result->Collision);
			LamplighterLight::ExtractSources(*Snapshot, Result->LightSources);
		});
	PendingSnapshotMeshes.Add(MoveTemp(Pending));
}

void AWorldGenerator::ProcessNeighborRemeshes()
{
	if (PendingNeighborRemeshes.Num() == 0)
	{
		return;
	}

	const bool bLoading = !bPlayerReleased;
	const double StartSeconds = FPlatformTime::Seconds();
	const double BudgetMs = bLoading
		? 12.0
		: FMath::Max(0.5, static_cast<double>(MaxGenerationTimeMs) * 0.5);
	const int32 MaxPerTick = bLoading ? MAX_int32 : 2;
	int32 Remeshed = 0;
	while (PendingNeighborRemeshes.Num() > 0 && Remeshed < MaxPerTick)
	{
		if ((FPlatformTime::Seconds() - StartSeconds) * 1000.0 >= BudgetMs && Remeshed > 0)
		{
			break;
		}

		const FChunkCoord Coord = PendingNeighborRemeshes[0];
		PendingNeighborRemeshes.RemoveAt(0);
		PendingNeighborRemeshSet.Remove(Coord);

		if (AChunkActor* const* Found = ActiveChunks.Find(Coord))
		{
			BeginSnapshotMesh(*Found);
		}
		++Remeshed;
	}
}

int32 AWorldGenerator::GetPredictedTerrainHeight(int32 WorldX, int32 WorldY) const
{
	const EBiomeType Biome = GetBiomeAt(WorldX, WorldY);
	return GetTerrainHeight(WorldX, WorldY, Biome, GetDesertBlendAt(WorldX, WorldY));
}

FVoxelTerrainSettings AWorldGenerator::BuildTerrainSettings() const
{
	FVoxelTerrainSettings Settings;
	Settings.Noise = Noise;
	Settings.WorldSeed = WorldSeed;
	Settings.ChunkHeight = ChunkHeight;
	Settings.BiomeBlendWarp = BiomeBlendWarp;
	Settings.BiomeBlendNoise = BiomeBlendNoise;
	Settings.BiomeHeightRamp = BiomeHeightRamp;
	Settings.bEnableCaves = bEnableCaves;
	Settings.bEnableOres = bEnableOres;
	return Settings;
}

void AWorldGenerator::SampleBiomeFields(int32 WorldX, int32 WorldY, float& OutContinental, float& OutTemp, float& OutMoisture) const
{
	LamplighterTerrain::SampleBiomeFields(
		BuildTerrainSettings(), WorldX, WorldY, OutContinental, OutTemp, OutMoisture);
}

float AWorldGenerator::GetBiomeBlendBand(int32 WorldX, int32 WorldY) const
{
	return LamplighterTerrain::GetBiomeBlendBand(BuildTerrainSettings(), WorldX, WorldY);
}

EBiomeType AWorldGenerator::ClassifyBiomeFields(float Continental, float Temp, float Moisture) const
{
	return LamplighterTerrain::ClassifyBiomeFields(Continental, Temp, Moisture);
}

float AWorldGenerator::DesertBlendFromFields(int32 WorldX, int32 WorldY, float Temp, float Moisture) const
{
	return LamplighterTerrain::DesertBlendFromFields(
		BuildTerrainSettings(), WorldX, WorldY, Temp, Moisture);
}

EBiomeType AWorldGenerator::GetBiomeAt(int32 WorldX, int32 WorldY) const
{
	const FVoxelTerrainSettings Settings = BuildTerrainSettings();
	float Continental = 0.0f;
	float Temp = 0.0f;
	float Moisture = 0.0f;
	LamplighterTerrain::SampleBiomeFields(Settings, WorldX, WorldY, Continental, Temp, Moisture);
	return LamplighterTerrain::ClassifyBiomeFields(Continental, Temp, Moisture);
}

float AWorldGenerator::GetDesertBlendAt(int32 WorldX, int32 WorldY) const
{
	const FVoxelTerrainSettings Settings = BuildTerrainSettings();
	float Continental = 0.0f;
	float Temp = 0.0f;
	float Moisture = 0.0f;
	LamplighterTerrain::SampleBiomeFields(Settings, WorldX, WorldY, Continental, Temp, Moisture);
	return LamplighterTerrain::DesertBlendFromFields(Settings, WorldX, WorldY, Temp, Moisture);
}

int32 AWorldGenerator::GetTerrainHeight(int32 WorldX, int32 WorldY, EBiomeType Biome, float DesertBlend) const
{
	return LamplighterTerrain::GetTerrainHeight(
		BuildTerrainSettings(), WorldX, WorldY, Biome, DesertBlend);
}

void AWorldGenerator::GenerateTree(AChunkActor* Chunk, int32 LocalX, int32 LocalY, int32 SurfaceZ, EBiomeType Biome)
{
	FVoxelStructureGenerator::GenerateTree(Chunk, LocalX, LocalY, SurfaceZ, ChunkHeight, Biome);
}

void AWorldGenerator::GenerateVillageHouse(AChunkActor* Chunk, int32 CenterX, int32 CenterY, int32 SurfaceZ)
{
	FVoxelStructureGenerator::GenerateVillageHouse(Chunk, CenterX, CenterY, SurfaceZ, ChunkHeight);
}

void AWorldGenerator::GenerateChunkData(AChunkActor* Chunk, const bool bImmediateMesh)
{
	if (!Chunk)
	{
		return;
	}

	FVoxelTerrainResult Result;
	LamplighterTerrain::GenerateChunk(BuildTerrainSettings(), Chunk->ChunkCoord, Result);
	PublishGeneratedChunk(Chunk, Result, bImmediateMesh);
}

void AWorldGenerator::PublishGeneratedChunk(
	AChunkActor* Chunk,
	const FVoxelTerrainResult& Result,
	const bool bImmediateMesh)
{
	if (!Chunk || !Result.IsValid())
	{
		return;
	}

	const FChunkCoord Coord = Chunk->ChunkCoord;
	Chunk->SetGeneratedBlocks(Result.Blocks);

	// Phase 2: Flora & Trees (Separate pass so air above surface does not overwrite positive Dx/Dy leaves!)
	if (bEnableTrees)
	{
		for (int32 X = 2; X <= CHUNK_SIZE_X - 3; ++X)
		{
			for (int32 Y = 2; Y <= CHUNK_SIZE_Y - 3; ++Y)
			{
				const int32 WorldX = (Coord.X * CHUNK_SIZE_X) + X;
				const int32 WorldY = (Coord.Y * CHUNK_SIZE_Y) + Y;
				const int32 Column = X + Y * CHUNK_SIZE_X;

				const EBiomeType Biome = static_cast<EBiomeType>(Result.ColumnBiomes[Column]);
				const int32 TerrainHeight = Result.ColumnHeights[Column];

				uint32 THash = (static_cast<uint32>(WorldX) * 374761393u) ^ (static_cast<uint32>(WorldY) * 668265263u) ^ static_cast<uint32>(WorldSeed);
				THash = (THash ^ (THash >> 13)) * 1274126177u;
				const float TreeRoll = static_cast<float>(THash & 0xFFFF) / 65535.0f;

				bool bSpawnTree = false;

				if (Biome == EBiomeType::Forest && TreeRoll < 0.040f)
				{
					bSpawnTree = true;
				}
				else if (Biome == EBiomeType::HorrorForest && TreeRoll < 0.030f)
				{
					bSpawnTree = true;
				}
				else if (Biome == EBiomeType::Plains && TreeRoll < 0.008f)
				{
					bSpawnTree = true;
				}

				if (bSpawnTree && TerrainHeight + 8 < ChunkHeight)
				{
					GenerateTree(Chunk, X, Y, TerrainHeight, Biome);
				}
			}
		}
	}

	// Procedural Village Generation in Plains or Desert
	const int32 CenterWorldX = (Coord.X * CHUNK_SIZE_X) + 8;
	const int32 CenterWorldY = (Coord.Y * CHUNK_SIZE_Y) + 8;
	const EBiomeType CenterBiome = GetBiomeAt(CenterWorldX, CenterWorldY);

	if (CenterBiome == EBiomeType::Plains || CenterBiome == EBiomeType::Desert)
	{
		const uint32 VHash = (static_cast<uint32>(Coord.X * 198491317) ^ static_cast<uint32>(Coord.Y * 6542989) ^ static_cast<uint32>(WorldSeed));
		if ((VHash % 7) == 0)
		{
			const int32 CenterSurfaceZ = GetTerrainHeight(CenterWorldX, CenterWorldY, CenterBiome, GetDesertBlendAt(CenterWorldX, CenterWorldY));
			if (CenterSurfaceZ + 8 < ChunkHeight)
			{
				GenerateVillageHouse(Chunk, 8, 8, CenterSurfaceZ);
			}
		}
	}

	// Authored POIs stamp after terrain/flora/village and before saved player deltas, so player
	// edits always win.
	StampPOIInChunk(Chunk);

	// Load persistent player modifications from disk. The delta is overlaid on the pending
	// generated buffer, never written straight to BlockData, so ApplyPendingData publishes one
	// coherent chunk and the edits survive.
	LoadChunkDelta(Chunk);

	Chunk->ApplyPendingData();
	UpdateNeighborChunkMeshes(Coord, !bPlayerReleased);
	if (bImmediateMesh)
	{
		// Spawn pre-generation must collide immediately: the player is placed on this terrain
		// in the same BeginPlay pass.
		Chunk->UpdateMesh();
	}
	else
	{
		BeginSnapshotMesh(Chunk);
	}
}

void AWorldGenerator::FreezePlayerForSpawn(APawn* Pawn, APlayerController* PC)
{
	if (!Pawn)
	{
		return;
	}

	if (PC)
	{
		Pawn->DisableInput(PC);
	}

	if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
}

void AWorldGenerator::EnsureSpawnChunksAround(const FChunkCoord& Coord)
{
	for (int32 Dx = -2; Dx <= 2; ++Dx)
	{
		for (int32 Dy = -2; Dy <= 2; ++Dy)
		{
			const FChunkCoord Neighbor(Coord.X + Dx, Coord.Y + Dy);
			if (ActiveChunks.Contains(Neighbor))
			{
				continue;
			}

			if (AChunkActor* Chunk = SpawnChunk(Neighbor))
			{
				ActiveChunks.Add(Neighbor, Chunk);
				GenerateChunkData(Chunk, true);
			}
		}
	}
}

bool AWorldGenerator::PlacePawnAtSafeSpawn(APawn* Pawn, const FVector& DesiredLocation)
{
	UWorld* World = GetWorld();
	if (!World || !Pawn)
	{
		return false;
	}

	const UCapsuleComponent* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>();
	const float CapsuleHalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f;
	const float CapsuleRadius = Capsule ? Capsule->GetScaledCapsuleRadius() : 34.0f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WorldSpawnPlacement), false, Pawn);
	const float X = DesiredLocation.X;
	const float Y = DesiredLocation.Y;
	const float TraceTop = (static_cast<float>(ChunkHeight) + 2.0f) * BlockScale;
	const float TraceBottom = -2.0f * BlockScale;

	FHitResult FloorHit;
	const bool bHitFloor = World->LineTraceSingleByChannel(
		FloorHit,
		FVector(X, Y, TraceTop),
		FVector(X, Y, TraceBottom),
		ECC_WorldStatic,
		Params);

	float SurfaceZ = 0.0f;
	if (bHitFloor)
	{
		SurfaceZ = FloorHit.ImpactPoint.Z;
	}
	else
	{
		// No collision yet: only trust an already-streamed heightmap. Never use predicted
		// terrain here, otherwise the pawn is placed on a floor that does not exist yet.
		const int32 VoxelX = FMath::FloorToInt(X / BlockScale);
		const int32 VoxelY = FMath::FloorToInt(Y / BlockScale);
		const int32 Height = GetHeightAtVoxel(VoxelX, VoxelY);
		if (Height < 0)
		{
			return false;
		}
		SurfaceZ = (static_cast<float>(Height) + 1.0f) * BlockScale;
	}

	float StandZ = SurfaceZ + CapsuleHalfHeight + 2.0f;
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight);
	for (int32 Step = 0; Step < 16; ++Step)
	{
		const bool bBlocked = World->OverlapBlockingTestByChannel(
			FVector(X, Y, StandZ), FQuat::Identity, ECC_Pawn, Shape, Params);
		if (!bBlocked)
		{
			break;
		}
		// Step up one block at a time: exactly enough to unstuck from terrain or a built floor.
		StandZ += BlockScale;
	}

	if (World->OverlapBlockingTestByChannel(
		FVector(X, Y, StandZ), FQuat::Identity, ECC_Pawn, Shape, Params))
	{
		return false;
	}

	Pawn->SetActorLocation(FVector(X, Y, StandZ), false, nullptr, ETeleportType::TeleportPhysics);
	return true;
}

void AWorldGenerator::TryCompleteWorldSpawn()
{
	if (bWorldSpawnReady)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double ElapsedSeconds = FPlatformTime::Seconds() - WorldSpawnGateStartSeconds;
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;

	// The pawn may appear after the generator's BeginPlay; keep it frozen until placement.
	if (Pawn)
	{
		FreezePlayerForSpawn(Pawn, PC);
	}
	else
	{
		// Headless or delayed possession: do not hold the loading screen forever.
		if (ElapsedSeconds > 10.0)
		{
			CompleteWorldSpawn(nullptr, nullptr);
		}
		return;
	}

	FVector DesiredLocation = Pawn->GetActorLocation();
	if (bHasLoadedSaveData && LoadedSaveData.bHasPlayerState)
	{
		DesiredLocation = LoadedSaveData.PlayerLocation;
	}

	EnsureSpawnChunksAround(WorldLocationToChunkCoord(DesiredLocation));

	if (PlacePawnAtSafeSpawn(Pawn, DesiredLocation))
	{
		CompleteWorldSpawn(Pawn, PC);
		return;
	}

	// Collision never became ready: after a generous retry window, place on the predicted
	// surface with extra clearance instead of leaving the player frozen forever.
	if (ElapsedSeconds > 12.0)
	{
		const int32 VoxelX = FMath::FloorToInt(DesiredLocation.X / BlockScale);
		const int32 VoxelY = FMath::FloorToInt(DesiredLocation.Y / BlockScale);
		const int32 Height = GetPredictedTerrainHeight(VoxelX, VoxelY);
		float FallbackZ = (static_cast<float>(Height) + 4.0f) * BlockScale;
		if (const UCapsuleComponent* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>())
		{
			FallbackZ += Capsule->GetScaledCapsuleHalfHeight();
		}
		Pawn->SetActorLocation(
			FVector(DesiredLocation.X, DesiredLocation.Y, FallbackZ),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
		CompleteWorldSpawn(Pawn, PC);
	}
}

void AWorldGenerator::CompleteWorldSpawn(APawn* Pawn, APlayerController* PC)
{
	if (bWorldSpawnReady)
	{
		return;
	}

	if (Pawn)
	{
		if (bHasLoadedSaveData && LoadedSaveData.bHasPlayerState && PC)
		{
			PC->SetControlRotation(LoadedSaveData.PlayerRotation);
		}

		if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
		{
			Movement->SetMovementMode(MOVE_Walking);
		}

		if (PC)
		{
			Pawn->EnableInput(PC);
		}
	}

	bWorldSpawnReady = true;

	if (bPendingPlayerRestore && Pawn)
	{
		ApplyLoadedPlayerState();
	}

	UE_LOG(LogWorldGenerator, Log,
		TEXT("WorldGenerator: spawn ready; player at %s."),
		Pawn ? *Pawn->GetActorLocation().ToString() : TEXT("<none>"));
}

void AWorldGenerator::LogLoadProgress()
{
	const double NowSeconds = FPlatformTime::Seconds();
	if (NowSeconds < NextLoadTraceSeconds)
	{
		return;
	}
	NextLoadTraceSeconds = NowSeconds + 1.0;

	int32 WithData = 0;
	int32 WithMesh = 0;
	for (const TPair<FChunkCoord, AChunkActor*>& Pair : ActiveChunks)
	{
		const AChunkActor* Chunk = Pair.Value;
		if (IsValid(Chunk) && Chunk->HasGeneratedData())
		{
			++WithData;
			if (Chunk->GetMeshSectionCount() > 0)
			{
				++WithMesh;
			}
		}
	}

	UE_LOG(LogWorldGenerator, Display,
		TEXT("Load trace: %.1fs active=%d data=%d meshed=%d genQueue=%d pendingGen=%d pendingMesh=%d remesh=%d neighbor=%d"),
		NowSeconds - WorldSpawnGateStartSeconds,
		ActiveChunks.Num(),
		WithData,
		WithMesh,
		GenerationQueue.Num(),
		PendingTerrainGens.Num(),
		PendingSnapshotMeshes.Num(),
		RemeshQueue.Num(),
		PendingNeighborRemeshes.Num());
}

bool AWorldGenerator::IsChunkCollisionReady(const FChunkCoord& Coord) const
{
	const AChunkActor* Chunk = ActiveChunks.FindRef(Coord);
	return IsValid(Chunk) && Chunk->HasGeneratedData() && Chunk->HasCollisionSection();
}

void AWorldGenerator::GuardPlayerCollision()
{
	if (!bPlayerReleased)
	{
		return;
	}

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}

	const FVector Location = Pawn->GetActorLocation();
	const FChunkCoord Coord = WorldLocationToChunkCoord(Location);
	const AChunkActor* Chunk = ActiveChunks.FindRef(Coord);
	const bool bCollisionReady = IsValid(Chunk)
		&& Chunk->HasGeneratedData()
		&& Chunk->HasCollisionSection();

	UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>();
	if (!bCollisionReady)
	{
		if (!bPlayerCollisionWait)
		{
			bPlayerCollisionWait = true;
			LastSafePlayerLocation = Location;
			if (Movement)
			{
				Movement->StopMovementImmediately();
				Movement->DisableMovement();
			}
			UE_LOG(LogWorldGenerator, Log,
				TEXT("WorldGenerator: waiting for collision at chunk (%d,%d)."),
				Coord.X, Coord.Y);
		}

		// If the pawn already crossed into the missing chunk and is sinking, keep it at the
		// last safe location instead of letting it fall through the world.
		if (Location.Z < LastSafePlayerLocation.Z - 2.0f * BlockScale)
		{
			Pawn->SetActorLocation(
				LastSafePlayerLocation,
				false,
				nullptr,
				ETeleportType::TeleportPhysics);
		}
		return;
	}

	if (bPlayerCollisionWait)
	{
		bPlayerCollisionWait = false;
		if (Movement)
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
		UE_LOG(LogWorldGenerator, Log,
			TEXT("WorldGenerator: collision ready at chunk (%d,%d); player resumed."),
			Coord.X, Coord.Y);
	}

	LastSafePlayerLocation = Location;
}

bool AWorldGenerator::IsWorldLoadComplete() const
{
	if (!bWorldSpawnReady)
	{
		return false;
	}

	if (GenerationQueue.Num() > 0 || GeneratingChunks.Num() > 0)
	{
		return false;
	}
	if (PendingTerrainGens.Num() > 0)
	{
		return false;
	}
	if (PendingSnapshotMeshes.Num() > 0 || DirtySnapshotMeshCoords.Num() > 0)
	{
		return false;
	}
	if (RemeshQueue.Num() > 0 || PendingNeighborRemeshes.Num() > 0)
	{
		return false;
	}

	// Every active chunk must have data and a mesh; this is the guarantee that the screen never
	// opens on holes, even if a worker result arrived out of order.
	for (const TPair<FChunkCoord, AChunkActor*>& Pair : ActiveChunks)
	{
		const AChunkActor* Chunk = Pair.Value;
		if (!IsValid(Chunk) || !Chunk->HasGeneratedData() || Chunk->GetMeshSectionCount() == 0)
		{
			return false;
		}
	}

	int32 ExpectedChunks = 0;
	for (int32 Dx = -RenderDistance; Dx <= RenderDistance; ++Dx)
	{
		for (int32 Dy = -RenderDistance; Dy <= RenderDistance; ++Dy)
		{
			if (Dx * Dx + Dy * Dy <= RenderDistance * RenderDistance)
			{
				++ExpectedChunks;
			}
		}
	}

	return ActiveChunks.Num() >= ExpectedChunks;
}

bool AWorldGenerator::PlacePlayerAtSafeLocation(const FVector& DesiredLocation)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}

	EnsureSpawnChunksAround(WorldLocationToChunkCoord(DesiredLocation));
	return PlacePawnAtSafeSpawn(Pawn, DesiredLocation);
}

void AWorldGenerator::AuditActiveChunks()
{
	TSet<FChunkCoord> Pending;
	for (const FPendingTerrainGen& PendingGen : PendingTerrainGens)
	{
		Pending.Add(PendingGen.Coord);
	}
	for (const FChunkCoord& Coord : GenerationQueue)
	{
		Pending.Add(Coord);
	}
	for (const FChunkCoord& Coord : GeneratingChunks)
	{
		Pending.Add(Coord);
	}
	// A chunk whose worker mesh is still in flight legitimately has no section yet. Auditing it
	// here rebuilt the same chunk synchronously and produced the 87 false "no mesh" repairs
	// seen in the audit capture.
	for (const FPendingSnapshotMesh& PendingMesh : PendingSnapshotMeshes)
	{
		Pending.Add(PendingMesh.Coord);
	}

	for (const TPair<FChunkCoord, AChunkActor*>& Pair : ActiveChunks)
	{
		AChunkActor* Chunk = Pair.Value;
		if (!IsValid(Chunk) || Pending.Contains(Pair.Key))
		{
			continue;
		}

		if (!Chunk->HasGeneratedData())
		{
			UE_LOG(LogWorldGenerator, Warning,
				TEXT("WorldGenerator: chunk (%d,%d) has no data; regenerating."),
				Pair.Key.X, Pair.Key.Y);
			GenerateChunkData(Chunk, false);
			continue;
		}

		if (Chunk->GetMeshSectionCount() == 0)
		{
			UE_LOG(LogWorldGenerator, Warning,
				TEXT("WorldGenerator: chunk (%d,%d) has no mesh; rebuilding synchronously."),
				Pair.Key.X, Pair.Key.Y);
			Chunk->UpdateMesh();
		}
	}
}

void AWorldGenerator::ReleasePlayerAfterLoad()
{
	if (bPlayerReleased)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (Pawn)
	{
		if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}

	if (PC)
	{
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
	}

	bPlayerReleased = true;
	NotifyLoadingScreenWorldReady();

	if (IsWorldLoadComplete())
	{
		UE_LOG(LogWorldGenerator, Log, TEXT("WorldGenerator: render ring loaded; player released."));
	}
	else
	{
		UE_LOG(LogWorldGenerator, Warning,
			TEXT("WorldGenerator: releasing the player after the load timeout; the ring may still stream."));
	}
}

void AWorldGenerator::RescueFallenPlayer()
{
	if (!bWorldSpawnReady)
	{
		return;
	}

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

	// Caves start at block Z=4 (top at 5 * BlockScale). Below that, the pawn can only be under
	// the world: either in the void or standing on the bedrock layer after a fall-through.
	const float LowestCaveTopZ = 5.0f * BlockScale;
	const FVector Location = Pawn->GetActorLocation();
	if (Location.Z > LowestCaveTopZ)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (Now - LastPlayerRescueSeconds < 0.75)
	{
		return;
	}
	LastPlayerRescueSeconds = Now;

	UE_LOG(LogWorldGenerator, Warning,
		TEXT("WorldGenerator: player fell below the world at %s; rescuing to the surface."),
		*Location.ToString());

	EnsureSpawnChunksAround(WorldLocationToChunkCoord(Location));
	if (!PlacePawnAtSafeSpawn(Pawn, Location))
	{
		// Keep the pawn frozen and retry on the next rescue tick instead of falling forever.
		if (UCharacterMovementComponent* Movement = Pawn->FindComponentByClass<UCharacterMovementComponent>())
		{
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
	}
}

void AWorldGenerator::NotifyLoadingScreenWorldReady()
{
	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	if (ULoadingScreenManager* Loading = GameInstance->GetSubsystem<ULoadingScreenManager>())
	{
		Loading->NotifyWorldReady();
	}
}

bool AWorldGenerator::IsLoadingScreenActive() const
{
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (const ULoadingScreenManager* Loading = GameInstance->GetSubsystem<ULoadingScreenManager>())
		{
			// Waiting state survives the viewport rebuild during level travel; the widget may
			// not be in the new viewport for a frame.
			return Loading->IsWaitingForWorld();
		}
	}
	return false;
}

bool AWorldGenerator::IsTerrainGenerationPending(const FChunkCoord& Coord) const
{
	for (const FPendingTerrainGen& Pending : PendingTerrainGens)
	{
		if (Pending.Coord == Coord)
		{
			return true;
		}
	}
	return false;
}

void AWorldGenerator::LaunchAsyncTerrainGeneration(AChunkActor* Chunk)
{
	if (!IsValid(Chunk) || IsTerrainGenerationPending(Chunk->ChunkCoord))
	{
		return;
	}

	// Capture plain data only: the worker never dereferences the actor or the generator.
	const FVoxelTerrainSettings Settings = BuildTerrainSettings();
	const FChunkCoord Coord = Chunk->ChunkCoord;
	TSharedPtr<FVoxelTerrainResult> Result = MakeShared<FVoxelTerrainResult>();

	FPendingTerrainGen Pending;
	Pending.Coord = Coord;
	Pending.Chunk = Chunk;
	Pending.Result = Result;
	Pending.Future = Async(EAsyncExecution::ThreadPool,
		[Settings, Coord, Result]()
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(AWorldGenerator_TerrainWorker);
			LamplighterTerrain::GenerateChunk(Settings, Coord, *Result);
		});
	PendingTerrainGens.Add(MoveTemp(Pending));
}

void AWorldGenerator::ProcessCompletedTerrainGens()
{
	if (PendingTerrainGens.Num() == 0)
	{
		return;
	}

	const double BudgetStartSeconds = FPlatformTime::Seconds();
	const double BudgetMs = static_cast<double>(FMath::Max(MaxGenerationTimeMs, 0.5f));
	int32 Published = 0;

	// Publish the nearest ready chunk first: the generation queue is sorted by distance, so the
	// oldest results are the closest and must not be starved by far chunks finishing earlier.
	while (true)
	{
		int32 BestIndex = INDEX_NONE;
		int32 BestDistSq = MAX_int32;
		for (int32 i = 0; i < PendingTerrainGens.Num(); ++i)
		{
			const FPendingTerrainGen& Pending = PendingTerrainGens[i];
			if (!Pending.Future.IsReady())
			{
				continue;
			}
			const int32 DistSq = FMath::Square(Pending.Coord.X - CurrentPlayerChunkCoord.X)
				+ FMath::Square(Pending.Coord.Y - CurrentPlayerChunkCoord.Y);
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				BestIndex = i;
			}
		}

		if (BestIndex == INDEX_NONE)
		{
			break;
		}

		if (Published > 0
			&& (FPlatformTime::Seconds() - BudgetStartSeconds) * 1000.0 >= BudgetMs)
		{
			break;
		}

		FPendingTerrainGen Pending = MoveTemp(PendingTerrainGens[BestIndex]);
		PendingTerrainGens.RemoveAt(BestIndex);

		AChunkActor* Chunk = Pending.Chunk.Get();

		// Drop results whose chunk streamed out or was replaced while the worker ran. Publishing
		// into a stale actor would leak a mesh into a chunk that is no longer in the ring.
		if (!IsValid(Chunk) || ActiveChunks.FindRef(Pending.Coord) != Chunk)
		{
			continue;
		}

		if (Pending.Result.IsValid() && Pending.Result->IsValid())
		{
			const double PublishStartSeconds = FPlatformTime::Seconds();
			PublishGeneratedChunk(Chunk, *Pending.Result);
			LastFrameStats.GenerationMs += (FPlatformTime::Seconds() - PublishStartSeconds) * 1000.0;
			++Published;
		}
		else
		{
			// A malformed worker result must never leave an invisible chunk: rebuild it now.
			UE_LOG(LogWorldGenerator, Warning,
				TEXT("WorldGenerator: worker terrain for chunk (%d,%d) was invalid; regenerating synchronously."),
				Pending.Coord.X, Pending.Coord.Y);
			GenerateChunkData(Chunk);
			++Published;
		}
	}
}

void AWorldGenerator::StampPOIInChunk(AChunkActor* Chunk)
{
	if (!bEnablePOIs || !Chunk)
	{
		return;
	}

	const FChunkCoord Coord = Chunk->ChunkCoord;
	const int32 BaseX = Coord.X * CHUNK_SIZE_X;
	const int32 BaseY = Coord.Y * CHUNK_SIZE_Y;
	const FIntPoint Region = LamplighterPOI::RegionForWorldColumn(BaseX, BaseY);

	// Cheap rejection before building the block list: most chunks in a POI region are far from
	// the actual pad. This keeps layout construction proportional to the POI footprint, not to
	// every chunk in the 1024-block region.
	int32 CandidateX = 0;
	int32 CandidateY = 0;
	LamplighterPOI::ComputeCandidate(Region, WorldSeed, CandidateX, CandidateY);
	constexpr int32 Half = LamplighterPOI::ChapelFootprint / 2;
	const int32 Reach = Half + LamplighterPOI::ChapelFeather;
	if (BaseX + CHUNK_SIZE_X - 1 < CandidateX - Reach
		|| BaseX > CandidateX + Reach
		|| BaseY + CHUNK_SIZE_Y - 1 < CandidateY - Reach
		|| BaseY > CandidateY + Reach)
	{
		return;
	}

	const FPOILayout Layout = LamplighterPOI::BuildLayout(
		Region,
		WorldSeed,
		ChunkHeight,
		[this](const int32 X, const int32 Y) { return GetPredictedTerrainHeight(X, Y); },
		[this](const int32 X, const int32 Y) { return GetBiomeAt(X, Y); },
		bForceChapelPOI);

	if (!Layout.IsValid())
	{
		return;
	}

	// The generation pass currently runs on the game thread; registration is a UObject write.
	// When async generation lands, move this call to the Game Thread publication step.
	if (UPOIWorldSubsystem* POI = GetWorld() ? GetWorld()->GetSubsystem<UPOIWorldSubsystem>() : nullptr)
	{
		POI->RegisterLayout(Layout, this);
	}

	const int32 MaxX = Layout.PadOrigin.X + Layout.Footprint - 1;
	const int32 MaxY = Layout.PadOrigin.Y + Layout.Footprint - 1;
	const int32 Feather = Layout.Feather;
	if (BaseX + CHUNK_SIZE_X - 1 < Layout.PadOrigin.X - Feather
		|| BaseX > MaxX + Feather
		|| BaseY + CHUNK_SIZE_Y - 1 < Layout.PadOrigin.Y - Feather
		|| BaseY > MaxY + Feather)
	{
		return;
	}

	// Flatten the pad and feather the edge into the surrounding terrain.
	for (int32 LocalX = 0; LocalX < CHUNK_SIZE_X; ++LocalX)
	{
		for (int32 LocalY = 0; LocalY < CHUNK_SIZE_Y; ++LocalY)
		{
			const int32 WorldX = BaseX + LocalX;
			const int32 WorldY = BaseY + LocalY;

			const int32 Dx = FMath::Max(FMath::Max(Layout.PadOrigin.X - WorldX, WorldX - MaxX), 0);
			const int32 Dy = FMath::Max(FMath::Max(Layout.PadOrigin.Y - WorldY, WorldY - MaxY), 0);
			const int32 Distance = FMath::Max(Dx, Dy);
			if (Distance > Feather)
			{
				continue;
			}

			const bool bInsidePad = Distance == 0;
			int32 TargetZ = Layout.PadZ;
			if (!bInsidePad)
			{
				const int32 TerrainZ = GetPredictedTerrainHeight(WorldX, WorldY);
				const float T = static_cast<float>(Distance) / static_cast<float>(Feather + 1);
				const float Smooth = T * T * (3.0f - 2.0f * T);
				TargetZ = FMath::RoundToInt(FMath::Lerp(static_cast<float>(Layout.PadZ), static_cast<float>(TerrainZ), Smooth));
			}

			const int32 ClearTop = FMath::Min(ChunkHeight - 1, FMath::Max(Layout.PadZ, TargetZ) + 24);
			for (int32 Z = TargetZ + 1; Z <= ClearTop; ++Z)
			{
				if (Chunk->GetBlock(LocalX, LocalY, Z) != static_cast<uint8>(EBlockType::Bedrock))
				{
					Chunk->SetBlockGenerated(LocalX, LocalY, Z, static_cast<uint8>(EBlockType::Air));
				}
			}

			const EBiomeType Biome = GetBiomeAt(WorldX, WorldY);
			const uint8 SurfaceBlock = bInsidePad
				? static_cast<uint8>(EBlockType::Stone)
				: (Biome == EBiomeType::Desert
					? static_cast<uint8>(EBlockType::Sand)
					: (Biome == EBiomeType::Mountains && TargetZ > static_cast<int32>(ChunkHeight * 0.65f)
						? static_cast<uint8>(EBlockType::Stone)
						: static_cast<uint8>(EBlockType::Grass)));
			const uint8 SubsoilBlock = bInsidePad
				? static_cast<uint8>(EBlockType::Cobblestone)
				: (Biome == EBiomeType::Desert
					? static_cast<uint8>(EBlockType::Sand)
					: static_cast<uint8>(EBlockType::Dirt));

			const int32 Bottom = FMath::Max(1, TargetZ - 8);
			for (int32 Z = TargetZ; Z >= Bottom; --Z)
			{
				Chunk->SetBlockGenerated(LocalX, LocalY, Z,
					Z == TargetZ ? SurfaceBlock : SubsoilBlock);
			}
		}
	}

	// Structural blocks, crypt air and containers, restricted to this chunk.
	for (const FPOIBlock& Block : Layout.Blocks)
	{
		const int32 LocalX = Block.Voxel.X - BaseX;
		const int32 LocalY = Block.Voxel.Y - BaseY;
		if (LocalX < 0 || LocalX >= CHUNK_SIZE_X || LocalY < 0 || LocalY >= CHUNK_SIZE_Y)
		{
			continue;
		}
		if (Block.Voxel.Z < 0 || Block.Voxel.Z >= ChunkHeight)
		{
			continue;
		}
		Chunk->SetBlockGenerated(LocalX, LocalY, Block.Voxel.Z, Block.BlockID);
	}
}

bool AWorldGenerator::BreakBlockAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ, uint8& OutDroppedBlockID)
{
	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(VoxelX) / static_cast<float>(CHUNK_SIZE_X));
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(VoxelY) / static_cast<float>(CHUNK_SIZE_Y));

	const FChunkCoord Coord(ChunkX, ChunkY);
	if (AChunkActor* const* FoundChunk = ActiveChunks.Find(Coord))
	{
		if (*FoundChunk)
		{
			const int32 LocalX = VoxelX - (ChunkX * CHUNK_SIZE_X);
			const int32 LocalY = VoxelY - (ChunkY * CHUNK_SIZE_Y);

			OutDroppedBlockID = (*FoundChunk)->GetBlock(LocalX, LocalY, VoxelZ);

			// Bedrock (25) and Air (0) cannot be broken
			if (OutDroppedBlockID == static_cast<uint8>(EBlockType::Bedrock) || OutDroppedBlockID == static_cast<uint8>(EBlockType::Air))
			{
				return false;
			}

			// Destroy block to Air
			(*FoundChunk)->SetBlock(LocalX, LocalY, VoxelZ, static_cast<uint8>(EBlockType::Air));
			(*FoundChunk)->UpdateMesh();

			const bool bWasGenerator = OutDroppedBlockID == static_cast<uint8>(EBlockType::Generator)
				&& FIntVector(VoxelX, VoxelY, VoxelZ) == GeneratorVoxel;
			if (bWasGenerator)
			{
				GeneratorVoxel = FIntVector(-1, -1, -1);
				bGeneratorRegistered = false;
				bGeneratorActive = false;
				GeneratorBurnRemaining = 0.0f;
				bGeneratorScanDone = true;
				bPowerStateDirty = true;
			}
			else if (OutDroppedBlockID == static_cast<uint8>(EBlockType::Electric_Lamp))
			{
				bPowerStateDirty = true;
			}
			else if (OutDroppedBlockID == static_cast<uint8>(EBlockType::Furnace))
			{
				// A broken furnace drops its contents and forgets its per-voxel state.
				const FIntVector FurnaceVoxel(VoxelX, VoxelY, VoxelZ);
				if (CraftingSmeltingSystem)
				{
					if (const FItemFurnaceState* State =
						CraftingSmeltingSystem->FindItemFurnace(FurnaceVoxel))
					{
						const FItemFurnaceState Contents = *State;
						CraftingSmeltingSystem->RemoveItemFurnace(FurnaceVoxel);

						const FVector DropLocation(
							(static_cast<float>(VoxelX) + 0.5f) * BlockScale,
							(static_cast<float>(VoxelY) + 0.5f) * BlockScale,
							(static_cast<float>(VoxelZ) + 0.8f) * BlockScale);
						auto DropStack = [this, &DropLocation](const int32 ItemID, const int32 Count)
						{
							if (ItemID <= 0 || Count <= 0 || !GetWorld())
							{
								return;
							}
							FActorSpawnParameters SpawnParams;
							SpawnParams.SpawnCollisionHandlingOverride =
								ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
							if (ABlockItemPickup* Pickup = GetWorld()->SpawnActor<ABlockItemPickup>(
								ABlockItemPickup::StaticClass(),
								DropLocation,
								FRotator::ZeroRotator,
								SpawnParams))
							{
								Pickup->InitializePickupById(ItemID, Count);
							}
						};
						DropStack(Contents.InputID, Contents.InputCount);
						DropStack(Contents.FuelID, Contents.FuelCount);
						DropStack(Contents.OutputID, Contents.OutputCount);
					}
				}
			}

			// The block is gone: destroy any mining crack overlay that was sitting on it.
			const FIntVector BrokenVoxel(VoxelX, VoxelY, VoxelZ);
			if (TWeakObjectPtr<ABlockCrackActor>* CrackEntry = BlockCrackOverlays.Find(BrokenVoxel))
			{
				if (ABlockCrackActor* CrackOverlay = CrackEntry->Get())
				{
					CrackOverlay->DestroyCrackOverlay();
				}
				BlockCrackOverlays.Remove(BrokenVoxel);
			}

			// If on boundary, update adjacent neighbor chunk
			if (LocalX == 0)
			{
				if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX - 1, ChunkY)))
					if (*Neighbor) (*Neighbor)->UpdateMesh();
			}
			else if (LocalX == CHUNK_SIZE_X - 1)
			{
				if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX + 1, ChunkY)))
					if (*Neighbor) (*Neighbor)->UpdateMesh();
			}

			if (LocalY == 0)
			{
				if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX, ChunkY - 1)))
					if (*Neighbor) (*Neighbor)->UpdateMesh();
			}
			else if (LocalY == CHUNK_SIZE_Y - 1)
			{
				if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX, ChunkY + 1)))
					if (*Neighbor) (*Neighbor)->UpdateMesh();
			}

			SaveChunkDelta(*FoundChunk);

			const FVector VoxelCenter(
				(static_cast<float>(VoxelX) + 0.5f) * BlockScale,
				(static_cast<float>(VoxelY) + 0.5f) * BlockScale,
				(static_cast<float>(VoxelZ) + 0.5f) * BlockScale
			);
			SpawnBlockItemDrop(VoxelCenter, OutDroppedBlockID);
			SpawnChaosBlockDestruction(VoxelCenter, OutDroppedBlockID, LastTargetedHitNormal, LastTargetedHitPoint);

			// Consume durability from the appropriate equipped tool in Baubles
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			if (PC && PC->GetPawn())
			{
				if (UBaublesSystem* Baubles = PC->GetPawn()->FindComponentByClass<UBaublesSystem>())
				{
					Baubles->ConsumeToolDurability(OutDroppedBlockID);
				}
			}

			// If block above is a Torch, pop it off since it can no longer rest on air
			if (VoxelZ + 1 < ChunkHeight)
			{
				uint8 AboveBlockID = 0;
				if (GetVoxelAt(VoxelX, VoxelY, VoxelZ + 1, AboveBlockID))
				{
					if (AboveBlockID == static_cast<uint8>(EBlockType::Torch) || AboveBlockID == 19)
					{
						uint8 UnusedDropped = 0;
						BreakBlockAtVoxel(VoxelX, VoxelY, VoxelZ + 1, UnusedDropped);
					}
				}
			}

			return true;
		}
	}

	OutDroppedBlockID = 0;
	return false;
}

bool AWorldGenerator::BreakBlock(const FVector& WorldLocation, uint8& OutDroppedBlockID)
{
	int32 VoxelX, VoxelY, VoxelZ;
	WorldLocationToVoxelCoord(WorldLocation, VoxelX, VoxelY, VoxelZ);
	return BreakBlockAtVoxel(VoxelX, VoxelY, VoxelZ, OutDroppedBlockID);
}

void AWorldGenerator::SpawnBlockItemDrop(const FVector& WorldLocation, uint8 DroppedBlockID)
{
	if (DroppedBlockID == 0 || DroppedBlockID == static_cast<uint8>(EBlockType::Bedrock))
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const FVector DropPos = WorldLocation + FVector(0.0f, 0.0f, BlockScale * 0.2f);

	ABlockItemPickup* Pickup = GetWorld()->SpawnActor<ABlockItemPickup>(
		ABlockItemPickup::StaticClass(),
		DropPos,
		FRotator::ZeroRotator,
		SpawnParams
	);

	if (Pickup)
	{
		Pickup->InitializePickup(DroppedBlockID, 1, TerrainMaterial);
	}
}

void AWorldGenerator::SpawnChaosBlockDestruction(
	const FVector& VoxelCenter,
	uint8 BlockID,
	const FVector& HitNormal,
	const FVector& HitPoint
)
{
	// Bedrock, Air, and non-solid Torch do not fracture into debris
	if (BlockID == 0 || BlockID == static_cast<uint8>(EBlockType::Bedrock) || BlockID == static_cast<uint8>(EBlockType::Torch) || BlockID == 19)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FTransform SpawnTransform(FRotator::ZeroRotator, VoxelCenter);
	AChaosBlockDestructionActor* DestructionActor = World->SpawnActorDeferred<AChaosBlockDestructionActor>(
		AChaosBlockDestructionActor::StaticClass(),
		SpawnTransform,
		nullptr,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn
	);

	if (DestructionActor)
	{
		DestructionActor->InitializeDestruction(
			BlockID,
			HitNormal,
			HitPoint.IsNearlyZero() ? VoxelCenter : HitPoint,
			BlockScale,
			TerrainMaterial
		);
		DestructionActor->FinishSpawning(SpawnTransform);
	}
}

bool AWorldGenerator::PlaceBlock(const FVector& WorldLocation, uint8 BlockID)
{
	if (BlockID == 0) return false;

	int32 VoxelX, VoxelY, VoxelZ;
	WorldLocationToVoxelCoord(WorldLocation, VoxelX, VoxelY, VoxelZ);

	if (VoxelZ < 0 || VoxelZ >= ChunkHeight) return false;

	// Torch constraint: cannot be placed on air or non-solid blocks
	if (BlockID == static_cast<uint8>(EBlockType::Torch) || BlockID == 19)
	{
		if (VoxelZ <= 0)
		{
			return false;
		}

		uint8 GroundBlockID = 0;
		if (!GetVoxelAt(VoxelX, VoxelY, VoxelZ - 1, GroundBlockID))
		{
			return false;
		}

		if (GroundBlockID == static_cast<uint8>(EBlockType::Air) ||
			GroundBlockID == static_cast<uint8>(EBlockType::Torch) ||
			GroundBlockID == 19)
		{
			return false;
		}
	}

	// Do not place inside already solid voxels
	uint8 ExistingBlock = 0;
	if (GetVoxelAt(VoxelX, VoxelY, VoxelZ, ExistingBlock) && ExistingBlock != static_cast<uint8>(EBlockType::Air))
	{
		return false;
	}

	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(VoxelX) / static_cast<float>(CHUNK_SIZE_X));
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(VoxelY) / static_cast<float>(CHUNK_SIZE_Y));

	const FChunkCoord Coord(ChunkX, ChunkY);
	if (AChunkActor* const* FoundChunk = ActiveChunks.Find(Coord))
	{
		if (*FoundChunk)
		{
			const int32 LocalX = VoxelX - (ChunkX * CHUNK_SIZE_X);
			const int32 LocalY = VoxelY - (ChunkY * CHUNK_SIZE_Y);

			(*FoundChunk)->SetBlock(LocalX, LocalY, VoxelZ, BlockID);
			(*FoundChunk)->UpdateMesh();

			if (LocalX == 0)
			{
				if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX - 1, ChunkY)))
					if (*Neighbor) (*Neighbor)->UpdateMesh();
			}
			else if (LocalX == CHUNK_SIZE_X - 1)
			{
				if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX + 1, ChunkY)))
					if (*Neighbor) (*Neighbor)->UpdateMesh();
			}

			if (LocalY == 0)
			{
				if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX, ChunkY - 1)))
					if (*Neighbor) (*Neighbor)->UpdateMesh();
			}
			else if (LocalY == CHUNK_SIZE_Y - 1)
			{
				if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX, ChunkY + 1)))
					if (*Neighbor) (*Neighbor)->UpdateMesh();
			}

			SaveChunkDelta(*FoundChunk);
			return true;
		}
	}
	return false;
}

EPlaceBlockResult AWorldGenerator::TryPlaceBlock(
	const FIntVector& Voxel,
	uint8 BlockID,
	uint8 Meta,
	bool bPlayerInitiated,
	bool bConsumeItem,
	const FVector& ReachOrigin,
	const FVector& ReachTarget)
{
	// G5 — bounds check
	if (Voxel.Z < 0 || Voxel.Z >= ChunkHeight)
	{
		LastPlacementResult = EPlaceBlockResult::OutOfBounds;
		return LastPlacementResult;
	}

	// G2 — placeable block check
	if (!FPlacementRules::IsPlaceableBlock(BlockID))
	{
		LastPlacementResult = EPlaceBlockResult::NotPlaceable;
		return LastPlacementResult;
	}

	// G1 — reach check (player-initiated only)
	if (bPlayerInitiated)
	{
		const float DistSq = FVector::DistSquared(ReachOrigin, ReachTarget);
		const float MaxReach = PlacementReach + PlacementReachTolerance;
		if (DistSq > FMath::Square(MaxReach))
		{
			LastPlacementResult = EPlaceBlockResult::OutOfReach;
			return LastPlacementResult;
		}
	}

	// G4 — cooldown check
	if (bPlayerInitiated)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now - LastPlaceTimeSeconds < PlaceCooldown)
		{
			LastPlacementResult = EPlaceBlockResult::Cooldown;
			return LastPlacementResult;
		}
	}

	// G6 — chunk loaded check
	AChunkActor* Chunk = FindChunkAt(Voxel.X, Voxel.Y);
	if (!Chunk)
	{
		LastPlacementResult = EPlaceBlockResult::ChunkUnloaded;
		return LastPlacementResult;
	}

	// G7 — occupied check
	uint8 ExistingBlock = 0;
	GetVoxelAt(Voxel.X, Voxel.Y, Voxel.Z, ExistingBlock);
	if (ExistingBlock != static_cast<uint8>(EBlockType::Air) &&
		!FPlacementRules::IsReplaceableBlock(ExistingBlock))
	{
		LastPlacementResult = EPlaceBlockResult::Occupied;
		return LastPlacementResult;
	}

	// G8 — support check
	auto BlockLookup = [this](const FIntVector& V) -> uint8
	{
		uint8 ID = 0;
		GetVoxelAt(V.X, V.Y, V.Z, ID);
		return ID;
	};
	if (!FPlacementRules::HasSupportFromNeighbours(Voxel, BlockLookup))
	{
		LastPlacementResult = EPlaceBlockResult::NoSupport;
		return LastPlacementResult;
	}

	// G9 — attach direction (for torches and attaching blocks)
	FIntVector AttachDir = FIntVector::ZeroValue;
	EPlaceBlockResult AttachResult = ResolveAttachDirection(Voxel, BlockID, Meta, AttachDir);
	if (AttachResult != EPlaceBlockResult::Success)
	{
		LastPlacementResult = AttachResult;
		return LastPlacementResult;
	}

	// G10 — pawn overlap check
	if (AnyPawnOverlapsVoxel(Voxel))
	{
		LastPlacementResult = EPlaceBlockResult::BlockedByPawn;
		return LastPlacementResult;
	}

	// G3 — item consumption
	if (bConsumeItem)
	{
		if (!ConsumePlacementItem(BlockID))
		{
			LastPlacementResult = EPlaceBlockResult::NoItem;
			return LastPlacementResult;
		}
	}

	// Commit: write the block
	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(Voxel.X) / static_cast<float>(CHUNK_SIZE_X));
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(Voxel.Y) / static_cast<float>(CHUNK_SIZE_Y));
	const FChunkCoord Coord(ChunkX, ChunkY);

	if (AChunkActor* const* FoundChunk = ActiveChunks.Find(Coord))
	{
		if (*FoundChunk)
		{
			const int32 LocalX = Voxel.X - (ChunkX * CHUNK_SIZE_X);
			const int32 LocalY = Voxel.Y - (ChunkY * CHUNK_SIZE_Y);

			(*FoundChunk)->SetBlock(LocalX, LocalY, Voxel.Z, BlockID);
			(*FoundChunk)->UpdateMesh();
			RemeshVoxelNeighbourhood(Voxel);

			// Handle torch placement metadata
			uint8 EncodedMeta = 0;
			if (BlockID == static_cast<uint8>(EBlockType::Torch) || BlockID == 19)
			{
				EncodedMeta = FPlacementRules::EncodeAttachMeta(AttachDir);
				(*FoundChunk)->SetBlockWithMeta(LocalX, LocalY, Voxel.Z, BlockID, EncodedMeta);
			}

			if (BlockID == static_cast<uint8>(EBlockType::Generator))
			{
				// LIGHT-01 v1 supports one active generator. The last placed one wins.
				GeneratorVoxel = Voxel;
				bGeneratorRegistered = true;
				GeneratorBurnRemaining = 0.0f;
				bGeneratorActive = false;
				bGeneratorScanDone = true;
				bPowerStateDirty = true;
			}
			else if (BlockID == static_cast<uint8>(EBlockType::Electric_Lamp))
			{
				bPowerStateDirty = true;
			}

			// Cascade support loss for replaced blocks
			if (ExistingBlock != static_cast<uint8>(EBlockType::Air))
			{
				CascadeSupportLoss(Voxel, 0);
			}

			LastPlaceTimeSeconds = FPlatformTime::Seconds();
			PlayPlacementFeedback(Voxel, BlockID, EncodedMeta);
			EmitPlacementNoise(Voxel, BlockID);

			LastPlacementResult = EPlaceBlockResult::Success;
			return LastPlacementResult;
		}
	}

	LastPlacementResult = EPlaceBlockResult::ChunkUnloaded;
	return LastPlacementResult;
}

EPlaceBlockResult AWorldGenerator::CanPlaceAtVoxel(
	const FIntVector& Voxel,
	uint8 BlockID,
	bool bPlayerInitiated,
	const FVector& ReachOrigin,
	const FVector& ReachTarget) const
{
	// Mirrors the gate order of TryPlaceBlock but writes nothing, consumes nothing and does
	// not touch LastPlaceTimeSeconds. Used by Blueprint previews and by tests.

	// G1 — reach
	if (bPlayerInitiated)
	{
		const float MaxReach = PlacementReach + PlacementReachTolerance;
		if (FVector::DistSquared(ReachOrigin, ReachTarget) > FMath::Square(MaxReach))
		{
			return EPlaceBlockResult::OutOfReach;
		}

		// G4 — cooldown
		if (FPlatformTime::Seconds() - LastPlaceTimeSeconds < PlaceCooldown)
		{
			return EPlaceBlockResult::Cooldown;
		}
	}

	// G2 — placeable
	if (!FPlacementRules::IsPlaceableBlock(BlockID))
	{
		return EPlaceBlockResult::NotPlaceable;
	}

	// G5 — bounds
	if (Voxel.Z < 0 || Voxel.Z >= ChunkHeight)
	{
		return EPlaceBlockResult::OutOfBounds;
	}

	// G6 — chunk resident
	if (!FindChunkAt(Voxel.X, Voxel.Y))
	{
		return EPlaceBlockResult::ChunkUnloaded;
	}

	// G7 — replaceable target
	const uint8 ExistingBlock = GetBlockAtVoxel(Voxel.X, Voxel.Y, Voxel.Z);
	if (ExistingBlock != 0 && !FPlacementRules::IsReplaceableBlock(ExistingBlock))
	{
		return EPlaceBlockResult::Occupied;
	}

	// G8 — face-adjacent support
	const bool bHasSupport = FPlacementRules::HasSupportFromNeighbours(
		Voxel,
		[this](const FIntVector& V) { return GetBlockAtVoxel(V.X, V.Y, V.Z); });
	if (!bHasSupport)
	{
		return EPlaceBlockResult::NoSupport;
	}

	// G9 — attachment direction
	FIntVector AttachDir = FIntVector::ZeroValue;
	if (ResolveAttachDirection(Voxel, BlockID, 0, AttachDir) != EPlaceBlockResult::Success)
	{
		return EPlaceBlockResult::BadAttach;
	}

	// G10 — pawn overlap
	if (AnyPawnOverlapsVoxel(Voxel))
	{
		return EPlaceBlockResult::BlockedByPawn;
	}

	return EPlaceBlockResult::Success;
}

FIntVector AWorldGenerator::ResolveVoxelFromWorld(const FVector& WorldLocation) const
{
	const FVector Scaled = WorldLocation / FMath::Max(BlockScale, KINDA_SMALL_NUMBER);
	return FIntVector(
		FMath::FloorToInt(Scaled.X),
		FMath::FloorToInt(Scaled.Y),
		FMath::FloorToInt(Scaled.Z));
}

TArray<FPOIInstance> AWorldGenerator::GetPOIs() const
{
	if (const UPOIWorldSubsystem* POI = GetWorld() ? GetWorld()->GetSubsystem<UPOIWorldSubsystem>() : nullptr)
	{
		return POI->GetInstancesArray();
	}
	return {};
}

FIntVector AWorldGenerator::ResolvePlacementVoxel(const FVector& ImpactPoint, const FVector& ImpactNormal) const
{
	// §4.2 — recover the hit voxel by stepping 0.25 blocks inward, then step one full voxel
	// along the dominant axis of the normal. Integer stepping is exact for axis-aligned faces.
	const FVector BreakSample = ImpactPoint - ImpactNormal * (BlockScale * 0.25f);
	const FIntVector BreakVoxel = ResolveVoxelFromWorld(BreakSample);
	return BreakVoxel + FPlacementRules::AxisStep(ImpactNormal);
}

uint8 AWorldGenerator::GetBlockAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ) const
{
	uint8 BlockID = 0;
	GetVoxelAt(VoxelX, VoxelY, VoxelZ, BlockID);
	return BlockID;
}

AChunkActor* AWorldGenerator::FindChunkAt(int32 WorldX, int32 WorldY) const
{
	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(WorldX) / static_cast<float>(CHUNK_SIZE_X));
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(WorldY) / static_cast<float>(CHUNK_SIZE_Y));
	const FChunkCoord Coord(ChunkX, ChunkY);
	if (const AChunkActor* const* Found = ActiveChunks.Find(Coord))
	{
		return const_cast<AChunkActor*>(*Found);
	}
	return nullptr;
}
bool AWorldGenerator::PlaceBlockAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ, uint8 BlockID, uint8 Meta, bool bPlayerInitiated)
{
	if (VoxelZ < 0 || VoxelZ >= ChunkHeight) return false;
	if (BlockID == 0) return false;

	const FIntVector Voxel(VoxelX, VoxelY, VoxelZ);
	EPlaceBlockResult Result = TryPlaceBlock(Voxel, BlockID, Meta, bPlayerInitiated, false, FVector::ZeroVector, FVector::ZeroVector);
	return Result == EPlaceBlockResult::Success;
}

bool AWorldGenerator::AnyPawnOverlapsVoxel(const FIntVector& Voxel) const
{
	// Check player capsule
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			APawn* Pawn = *It;
			if (!Pawn) continue;
			FVector CapsuleCenter = Pawn->GetActorLocation();
			float CapsuleRadius = 34.0f; // default
			float CapsuleHalfHeight = 88.0f; // default
			if (UCapsuleComponent* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>())
			{
				CapsuleRadius = Capsule->GetScaledCapsuleRadius();
				CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
			}
			FBox VoxelBox(
				FVector(Voxel.X * BlockScale, Voxel.Y * BlockScale, Voxel.Z * BlockScale),
				FVector((Voxel.X + 1) * BlockScale, (Voxel.Y + 1) * BlockScale, (Voxel.Z + 1) * BlockScale));
			if (FPlacementRules::VoxelOverlapsCapsule(Voxel, BlockScale, CapsuleCenter, CapsuleRadius, CapsuleHalfHeight, PlacementSkin))
			{
				return true;
			}
		}
	}
	return false;
}

bool AWorldGenerator::ConsumePlacementItem(uint8 BlockID)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		return false;
	}

	APawn* Pawn = PC->GetPawn();
	if (!Pawn)
	{
		return false;
	}

	// GDD §3.8: consume from the SELECTED quick slot, never from another slot that happens
	// to hold the same block. Scanning 0..8 first would decrement the wrong stack whenever
	// the player carries the same block in two slots.
	if (UUserWidget* QuickSlotsWidget = UQuickSlotsInventorySystem::ResolveQuickSlotsWidget(Pawn))
	{
		const int32 SelectedIndex = UQuickSlotsInventorySystem::GetSelectedQuickSlotIndex(QuickSlotsWidget);

		FQuickSlotData Selected = UQuickSlotsInventorySystem::GetQuickSlotData(SelectedIndex);
		if (Selected.ItemID != static_cast<int32>(BlockID) || Selected.ItemCount <= 0)
		{
			// The selected slot does not hold the block being placed: ItemMismatch.
			// If another slot does hold it, the caller's notion of the selected slot disagrees
			// with this one (usually a stale QuickSlots widget reference in Blueprint). Log the
			// two indices so the desync is visible instead of a silent refusal.
			for (int32 i = 0; i < 9; ++i)
			{
				if (i == SelectedIndex)
				{
					continue;
				}
				const FQuickSlotData Other = UQuickSlotsInventorySystem::GetQuickSlotData(i);
				if (Other.ItemID == static_cast<int32>(BlockID) && Other.ItemCount > 0)
				{
					UE_LOG(LogTemp, Warning,
						TEXT("Placement: selected slot %d does not hold block %d, but slot %d does. ")
						TEXT("The QuickSlots widget used for selection is probably stale."),
						SelectedIndex, BlockID, i);
					break;
				}
			}
			return false;
		}

		Selected.ItemCount--;
		if (Selected.ItemCount <= 0)
		{
			Selected.ItemID = 0;
			Selected.BlockID = 0;
			Selected.ItemCount = 0;
		}
		UQuickSlotsInventorySystem::SetQuickSlotData(SelectedIndex, Selected);
		UQuickSlotsInventorySystem::RefreshPlayerQuickSlotHud(Pawn);
		return true;
	}

	// Fallback for a headless context (automation test, no HUD): first matching slot.
	for (int32 i = 0; i < 9; ++i)
	{
		FQuickSlotData SlotData = UQuickSlotsInventorySystem::GetQuickSlotData(i);
		if (SlotData.ItemID == static_cast<int32>(BlockID) && SlotData.ItemCount > 0)
		{
			SlotData.ItemCount--;
			if (SlotData.ItemCount <= 0)
			{
				SlotData.ItemID = 0;
				SlotData.BlockID = 0;
				SlotData.ItemCount = 0;
			}
			UQuickSlotsInventorySystem::SetQuickSlotData(i, SlotData);
			UQuickSlotsInventorySystem::RefreshPlayerQuickSlotHud(Pawn);
			return true;
		}
	}

	return false;
}

EPlaceBlockResult AWorldGenerator::ResolveAttachDirection(const FIntVector& Voxel, uint8 BlockID, uint8 MetaHint, FIntVector& OutAttachDir) const
{
	// Non-attaching blocks: no attach direction needed.
	if (BlockID != static_cast<uint8>(EBlockType::Torch) && BlockID != 19)
	{
		OutAttachDir = FIntVector(0, 0, -1);
		return EPlaceBlockResult::Success;
	}

	// 1) Honour the caller's hint when it names a face that really carries a support.
	//    A Blueprint that encodes the wrong thing (e.g. a voxel instead of a direction)
	//    simply fails this test and falls through to the neighbourhood scan below.
	if (MetaHint <= 4)
	{
		const FIntVector HintDir = FPlacementRules::DecodeAttachMeta(MetaHint);
		uint8 HintNeighbour = 0;
		GetVoxelAt(Voxel.X + HintDir.X, Voxel.Y + HintDir.Y, Voxel.Z + HintDir.Z, HintNeighbour);
		if (FPlacementRules::IsSupportBlock(HintNeighbour))
		{
			// §3.5: a disabled mount (wall or ceiling) is a rejection, not a silent floor.
			if (!FPlacementRules::IsAttachDirectionAllowed(HintDir, bAllowWallTorches, bAllowCeilingTorches))
			{
				return EPlaceBlockResult::BadAttach;
			}
			OutAttachDir = HintDir;
			return EPlaceBlockResult::Success;
		}
	}

	// 2) Fallback: first supported face, floor first (§3.5 ordering).
	const FIntVector Directions[] = {
		FIntVector(0, 0, -1), // floor
		FIntVector(1, 0, 0),  // +X wall
		FIntVector(-1, 0, 0), // -X wall
		FIntVector(0, 1, 0),  // +Y wall
		FIntVector(0, -1, 0), // -Y wall
	};
	for (const FIntVector& Dir : Directions)
	{
		uint8 NeighborBlock = 0;
		GetVoxelAt(Voxel.X + Dir.X, Voxel.Y + Dir.Y, Voxel.Z + Dir.Z, NeighborBlock);
		if (!FPlacementRules::IsSupportBlock(NeighborBlock))
		{
			continue;
		}

		if (!FPlacementRules::IsAttachDirectionAllowed(Dir, bAllowWallTorches, bAllowCeilingTorches))
		{
			return EPlaceBlockResult::BadAttach;
		}

		OutAttachDir = Dir;
		return EPlaceBlockResult::Success;
	}

	return EPlaceBlockResult::BadAttach;
}

void AWorldGenerator::PlayPlacementFeedback(const FIntVector& Voxel, uint8 BlockID, uint8 Meta)
{
	// Play placement sound
	if (UWorld* World = GetWorld())
	{
		FVector Location = FVector(Voxel.X * BlockScale + BlockScale * 0.5f, Voxel.Y * BlockScale + BlockScale * 0.5f, Voxel.Z * BlockScale + BlockScale * 0.5f);
		// Sound cue would be played here via UGameplayStatics::PlaySoundAtLocation
		// For now, log
		UE_LOG(LogTemp, Log, TEXT("Placed block %d at (%d, %d, %d)"), BlockID, Voxel.X, Voxel.Y, Voxel.Z);
	}
}

FName AWorldGenerator::GetPlacementCueName(uint8 BlockID) const
{
	if (BlockID == static_cast<uint8>(EBlockType::Torch) || BlockID == 19)
	{
		return FName("SFX_Torch");
	}
	return FName("SFX_BlockPlace_Stone"); // default
}

void AWorldGenerator::EmitPlacementNoise(const FIntVector& Voxel, uint8 BlockID)
{
	int32 Loudness = FPlacementRules::GetPlaceNoiseLoudness(BlockID, 6, 2);
	// Emit noise event (would trigger mob awareness, etc.)
	UE_LOG(LogTemp, Log, TEXT("Placement noise emitted: loudness=%d at (%d, %d, %d)"), Loudness, Voxel.X, Voxel.Y, Voxel.Z);
}

void AWorldGenerator::CascadeSupportLoss(const FIntVector& Voxel, int32 Depth)
{
	// Pop attached blocks (torches) whose support just disappeared
	// Check each face-adjacent voxel
	const FIntVector Directions[] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};
	for (const FIntVector& Dir : Directions)
	{
		FIntVector NeighborVoxel = Voxel + Dir;
		uint8 NeighborBlock = 0;
		GetVoxelAt(NeighborVoxel.X, NeighborVoxel.Y, NeighborVoxel.Z, NeighborBlock);
		if (NeighborBlock == static_cast<uint8>(EBlockType::Torch) || NeighborBlock == 19)
		{
			// Check if the torch still has support
			FIntVector AttachDir = FIntVector::ZeroValue;
			if (ResolveAttachDirection(NeighborVoxel, NeighborBlock, 0, AttachDir) != EPlaceBlockResult::Success)
			{
				// Torch lost support, remove it
				uint8 DroppedID = 0;
				BreakBlockAtVoxel(NeighborVoxel.X, NeighborVoxel.Y, NeighborVoxel.Z, DroppedID);
				if (Depth < 4)
				{
					CascadeSupportLoss(NeighborVoxel, Depth + 1);
				}
			}
		}
	}
}

void AWorldGenerator::RemeshVoxelNeighbourhood(const FIntVector& Voxel)
{
	// Remesh the owning chunk and any chunk touching a voxel on a chunk border
	const int32 ChunkX = FMath::FloorToInt(static_cast<float>(Voxel.X) / static_cast<float>(CHUNK_SIZE_X));
	const int32 ChunkY = FMath::FloorToInt(static_cast<float>(Voxel.Y) / static_cast<float>(CHUNK_SIZE_Y));
	const FChunkCoord Coord(ChunkX, ChunkY);

	if (AChunkActor* const* FoundChunk = ActiveChunks.Find(Coord))
	{
		if (*FoundChunk)
		{
			(*FoundChunk)->UpdateMesh();
		}
	}

	// Check chunk borders
	const int32 LocalX = Voxel.X - (ChunkX * CHUNK_SIZE_X);
	const int32 LocalY = Voxel.Y - (ChunkY * CHUNK_SIZE_Y);

	if (LocalX == 0)
	{
		if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX - 1, ChunkY)))
			if (*Neighbor) (*Neighbor)->UpdateMesh();
	}
	else if (LocalX == CHUNK_SIZE_X - 1)
	{
		if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX + 1, ChunkY)))
			if (*Neighbor) (*Neighbor)->UpdateMesh();
	}
	if (LocalY == 0)
	{
		if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX, ChunkY - 1)))
			if (*Neighbor) (*Neighbor)->UpdateMesh();
	}
	else if (LocalY == CHUNK_SIZE_Y - 1)
	{
		if (AChunkActor* const* Neighbor = ActiveChunks.Find(FChunkCoord(ChunkX, ChunkY + 1)))
			if (*Neighbor) (*Neighbor)->UpdateMesh();
	}
}

float AWorldGenerator::GetBlockDurability(const uint8 BlockID) const
{
	return GetBlockDurabilityFromTable(BlockID);
}

bool AWorldGenerator::TraceForBlock(
	APlayerCameraManager* Camera,
	float MaxDistance,
	FVector& OutBreakBlockWorldPos,
	FVector& OutPlaceBlockWorldPos,
	uint8& OutHitBlockID
)
{
	if (!Camera)
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (PC)
		{
			Camera = PC->PlayerCameraManager;
		}
	}

	if (!Camera)
	{
		return false;
	}

	const FVector Start = Camera->GetCameraLocation();
	const FVector End = Start + (Camera->GetActorForwardVector() * MaxDistance);

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->GetPawn())
	{
		Params.AddIgnoredActor(PC->GetPawn());
	}

	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		if (Hit.GetActor() && Hit.GetActor()->IsA<AChunkActor>())
		{
			LastTargetedHitNormal = Hit.ImpactNormal;
			LastTargetedHitPoint = Hit.ImpactPoint;

			// Step inward along normal to identify the clicked block
			const FVector BreakSamplePos = Hit.ImpactPoint - (Hit.ImpactNormal * (BlockScale * 0.25f));
			int32 BX, BY, BZ;
			WorldLocationToVoxelCoord(BreakSamplePos, BX, BY, BZ);

			OutBreakBlockWorldPos = FVector(
				(static_cast<float>(BX) + 0.5f) * BlockScale,
				(static_cast<float>(BY) + 0.5f) * BlockScale,
				(static_cast<float>(BZ) + 0.5f) * BlockScale
			);

			// Step outward along normal to identify placement block
			const FVector PlaceSamplePos = Hit.ImpactPoint + (Hit.ImpactNormal * (BlockScale * 0.25f));
			int32 PX, PY, PZ;
			WorldLocationToVoxelCoord(PlaceSamplePos, PX, PY, PZ);

			OutPlaceBlockWorldPos = FVector(
				(static_cast<float>(PX) + 0.5f) * BlockScale,
				(static_cast<float>(PY) + 0.5f) * BlockScale,
				(static_cast<float>(PZ) + 0.5f) * BlockScale
			);

			GetVoxelAt(BX, BY, BZ, OutHitBlockID);
			return true;
		}
	}

	OutHitBlockID = 0;
	return false;
}

FString AWorldGenerator::GetChunkSaveFilePath(const FChunkCoord& Coord) const
{
	return WorldSavePath / FString::Printf(TEXT("Chunk_%d_%d.dat"), Coord.X, Coord.Y);
}

void AWorldGenerator::SaveChunkDelta(AChunkActor* Chunk)
{
	if (!Chunk || !Chunk->bIsModified)
	{
		return;
	}

	const FString FilePath = GetChunkSaveFilePath(Chunk->ChunkCoord);

	FBufferArchive Archive;
	uint32 Magic = 0x564F584C; // 'VOXL'
	Archive << Magic;

	// Count modified blocks by reading file or saving current state
	// For high performance, we write the modified state
	int32 TotalVoxels = Chunk->BlockData.Num();
	Archive << TotalVoxels;
	Archive.Serialize(Chunk->BlockData.GetData(), TotalVoxels);

	FFileHelper::SaveArrayToFile(Archive, *FilePath);
	Chunk->bIsModified = false;
}

bool AWorldGenerator::LoadChunkDelta(AChunkActor* Chunk)
{
	if (!Chunk)
	{
		return false;
	}

	const FString FilePath = GetChunkSaveFilePath(Chunk->ChunkCoord);
	if (!FPlatformFileManager::Get().GetPlatformFile().FileExists(*FilePath))
	{
		return false;
	}

	TArray<uint8> FileBytes;
	if (!FFileHelper::LoadFileToArray(FileBytes, *FilePath) || FileBytes.Num() < 8)
	{
		return false;
	}

	FMemoryReader Reader(FileBytes);
	uint32 Magic = 0;
	Reader << Magic;

	if (Magic != 0x564F584C)
	{
		return false;
	}

	int32 TotalVoxels = 0;
	Reader << TotalVoxels;

	const int32 TotalSize = CHUNK_SIZE_X * CHUNK_SIZE_Y * Chunk->ChunkHeight;
	if (TotalVoxels == TotalSize)
	{
		// Overlay the saved edits on the pending generated buffer. Writing straight to BlockData
		// would be overwritten by ApplyPendingData on the same generation pass.
		if (Chunk->PendingBlockData.Num() != TotalVoxels)
		{
			Chunk->PendingBlockData.SetNumZeroed(TotalVoxels);
		}
		Reader.Serialize(Chunk->PendingBlockData.GetData(), TotalVoxels);
		Chunk->bHasPendingData = true;
		return true;
	}

	return false;
}

bool AWorldGenerator::LoadWorldState()
{
	FWorldSaveData Data;
	FString Error;
	if (!LamplighterSave::LoadWorldState(WorldSavePath, Data, Error))
	{
		// A fresh world has no World.dat; that is not an error. A file that exists but cannot
		// be decoded is reported and left untouched, and the game falls back to a new world.
		if (LamplighterSave::HasWorldSave(WorldSavePath))
		{
			UE_LOG(LogWorldGenerator, Warning,
				TEXT("WorldGenerator: ignoring unreadable save '%s' (%s)."),
				*LamplighterSave::GetWorldSaveFilePath(WorldSavePath), *Error);
		}
		return false;
	}

	if (Data.WorldSeed != WorldSeed)
	{
		UE_LOG(LogWorldGenerator, Warning,
			TEXT("WorldGenerator: save seed %d does not match folder seed %d; ignoring the save."),
			Data.WorldSeed, WorldSeed);
		return false;
	}

	LoadedSaveData = Data;
	if (!Data.WorldName.IsEmpty())
	{
		WorldName = Data.WorldName;
	}

	if (DayNightCycleSystem)
	{
		DayNightCycleSystem->LoadWeatherState(
			Data.TimeOfDay,
			Data.DayCount,
			Data.CurrentWeather,
			Data.TargetWeather,
			Data.WeatherTransitionAlpha,
			Data.WeatherTimeRemaining);
	}

	for (int32 SlotIndex = 0; SlotIndex < UQuickSlotsInventorySystem::NUM_QUICK_SLOTS; ++SlotIndex)
	{
		FQuickSlotData SlotData;
		if (Data.QuickSlots.IsValidIndex(SlotIndex))
		{
			const FSavedQuickSlot& Saved = Data.QuickSlots[SlotIndex];
			// v2 saves carry only a block id; v3 stores the stable item id.
			SlotData.ItemID = Saved.ItemID > 0 ? Saved.ItemID : Saved.BlockID;
			SlotData.BlockID = Saved.BlockID;
			SlotData.ItemCount = Saved.ItemCount;
			SlotData.MaxStackSize = Saved.MaxStackSize > 0 ? Saved.MaxStackSize : UQuickSlotsInventorySystem::MAX_STACK_SIZE;
		}
		else
		{
			SlotData.MaxStackSize = UQuickSlotsInventorySystem::MAX_STACK_SIZE;
		}
		UQuickSlotsInventorySystem::SetQuickSlotData(SlotIndex, SlotData);
	}

	if (UPOIWorldSubsystem* POI = GetWorld() ? GetWorld()->GetSubsystem<UPOIWorldSubsystem>() : nullptr)
	{
		if (Data.POIs.Num() > 0)
		{
			POI->SetInstances(Data.POIs, this);
		}
	}

	BatteryCharges.Reset();
	for (const FSavedBattery& Battery : Data.Batteries)
	{
		BatteryCharges.Add(
			Battery.Voxel,
			FMath::Clamp(Battery.Charge, 0.0f, LamplighterPower::BatteryCapacitySeconds));
	}

	if (CraftingSmeltingSystem)
	{
		CraftingSmeltingSystem->ItemInputID = Data.ItemFurnace.InputID;
		CraftingSmeltingSystem->ItemInputCount = Data.ItemFurnace.InputCount;
		CraftingSmeltingSystem->ItemFuelID = Data.ItemFurnace.FuelID;
		CraftingSmeltingSystem->ItemFuelCount = Data.ItemFurnace.FuelCount;
		CraftingSmeltingSystem->ItemOutputID = Data.ItemFurnace.OutputID;
		CraftingSmeltingSystem->ItemOutputCount = Data.ItemFurnace.OutputCount;
		CraftingSmeltingSystem->ItemBurnRemaining = Data.ItemFurnace.BurnRemaining;
		CraftingSmeltingSystem->ItemCookProgress = Data.ItemFurnace.CookProgress;

		if (Data.Furnaces.Num() > 0)
		{
			TMap<FIntVector, FItemFurnaceState> FurnaceMap;
			for (const FSavedItemFurnaceRecord& Record : Data.Furnaces)
			{
				FItemFurnaceState State;
				State.InputID = Record.State.InputID;
				State.InputCount = Record.State.InputCount;
				State.FuelID = Record.State.FuelID;
				State.FuelCount = Record.State.FuelCount;
				State.OutputID = Record.State.OutputID;
				State.OutputCount = Record.State.OutputCount;
				State.BurnRemaining = Record.State.BurnRemaining;
				State.CookProgress = Record.State.CookProgress;
				FurnaceMap.Add(Record.Voxel, State);
			}
			CraftingSmeltingSystem->RestoreItemFurnaces(FurnaceMap);
		}
		else if (Data.ItemFurnace.InputCount > 0 || Data.ItemFurnace.FuelCount > 0
			|| Data.ItemFurnace.OutputCount > 0)
		{
			// v6 migration: one global furnace with no known voxel is applied to the first
			// placed furnace the player opens.
			FItemFurnaceState Legacy;
			Legacy.InputID = Data.ItemFurnace.InputID;
			Legacy.InputCount = Data.ItemFurnace.InputCount;
			Legacy.FuelID = Data.ItemFurnace.FuelID;
			Legacy.FuelCount = Data.ItemFurnace.FuelCount;
			Legacy.OutputID = Data.ItemFurnace.OutputID;
			Legacy.OutputCount = Data.ItemFurnace.OutputCount;
			Legacy.BurnRemaining = Data.ItemFurnace.BurnRemaining;
			Legacy.CookProgress = Data.ItemFurnace.CookProgress;
			CraftingSmeltingSystem->SetPendingLegacyFurnace(Legacy);
		}
	}

	if (Data.ToolTier <= static_cast<uint8>(EToolTier::Obsidian))
	{
		CurrentToolTier = static_cast<EToolTier>(Data.ToolTier);
	}

	UE_LOG(LogWorldGenerator, Log,
		TEXT("WorldGenerator: loaded '%s' (seed %d, day %d, %.2f ton, %d quick slots)."),
		*WorldName, Data.WorldSeed, Data.DayCount, Data.TimeOfDay, Data.QuickSlots.Num());

	return true;
}

void AWorldGenerator::ApplyLoadedPlayerState()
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
		// The pawn can spawn a frame after the world actor. Keep the restore pending until it
		// exists instead of dropping the saved position.
		return;
	}

	// Position is handled by the spawn gate (PlacePawnAtSafeSpawn) so a saved location inside
	// terrain or a player-built floor never drops the pawn through the world.
	if (bWorldSpawnReady)
	{
		PlacePawnAtSafeSpawn(Pawn, LoadedSaveData.PlayerLocation);
	}
	PC->SetControlRotation(LoadedSaveData.PlayerRotation);

	if (UPlayerVitalSystem* Vitals = Pawn->FindComponentByClass<UPlayerVitalSystem>())
	{
		Vitals->RestoreSaveState(
			LoadedSaveData.Health,
			LoadedSaveData.Stamina,
			LoadedSaveData.Armor,
			LoadedSaveData.CurrentXP,
			LoadedSaveData.Level,
			LoadedSaveData.XPToNextLevel);
	}

	if (UUserWidget* QuickSlotsWidget = UQuickSlotsInventorySystem::ResolveQuickSlotsWidget(Pawn))
	{
		UQuickSlotsInventorySystem::UpdateAllQuickSlotOpacities(QuickSlotsWidget);
	}

	bPendingPlayerRestore = false;

	UE_LOG(LogWorldGenerator, Log,
		TEXT("WorldGenerator: restored player at %s (HP %.1f)."),
		*LoadedSaveData.PlayerLocation.ToString(), LoadedSaveData.Health);
}

bool AWorldGenerator::SaveWorldState()
{
	FWorldSaveData Data;
	Data.WorldName = WorldName;
	Data.WorldSeed = WorldSeed;
	Data.ToolTier = static_cast<uint8>(CurrentToolTier);

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (Pawn)
	{
		Data.bHasPlayerState = true;
		Data.PlayerLocation = Pawn->GetActorLocation();
		Data.PlayerRotation = PC ? PC->GetControlRotation() : Pawn->GetActorRotation();

		if (const UPlayerVitalSystem* Vitals = Pawn->FindComponentByClass<UPlayerVitalSystem>())
		{
			Data.Health = Vitals->CurrentHealth;
			Data.Stamina = Vitals->CurrentStamina;
			Data.Armor = Vitals->GetArmorValue();
			Data.CurrentXP = Vitals->CurrentXP;
			Data.Level = Vitals->Level;
			Data.XPToNextLevel = Vitals->XPToNextLevel;
		}
	}
	else if (LoadedSaveData.bHasPlayerState)
	{
		// EndPlay can run after the pawn has been destroyed. Do not replace a valid player
		// snapshot with "no player": keep the last captured/loaded one.
		Data.bHasPlayerState = true;
		Data.PlayerLocation = LoadedSaveData.PlayerLocation;
		Data.PlayerRotation = LoadedSaveData.PlayerRotation;
		Data.Health = LoadedSaveData.Health;
		Data.Stamina = LoadedSaveData.Stamina;
		Data.Armor = LoadedSaveData.Armor;
		Data.CurrentXP = LoadedSaveData.CurrentXP;
		Data.Level = LoadedSaveData.Level;
		Data.XPToNextLevel = LoadedSaveData.XPToNextLevel;
		Data.ToolTier = LoadedSaveData.ToolTier;
	}

	if (DayNightCycleSystem)
	{
		int32 CurrentWeather = 0;
		int32 TargetWeather = 0;
		DayNightCycleSystem->SaveWeatherState(
			Data.TimeOfDay,
			Data.DayCount,
			CurrentWeather,
			TargetWeather,
			Data.WeatherTransitionAlpha,
			Data.WeatherTimeRemaining);
		Data.CurrentWeather = CurrentWeather;
		Data.TargetWeather = TargetWeather;
	}

	const TArray<FQuickSlotData> Slots = UQuickSlotsInventorySystem::GetAllQuickSlots();
	Data.QuickSlots.Reserve(Slots.Num());
	for (const FQuickSlotData& Slot : Slots)
	{
		FSavedQuickSlot Saved;
		Saved.ItemID = Slot.ItemID;
		Saved.BlockID = Slot.BlockID;
		Saved.ItemCount = Slot.ItemCount;
		Saved.MaxStackSize = Slot.MaxStackSize;
		Data.QuickSlots.Add(Saved);
	}

	if (UPOIWorldSubsystem* POI = GetWorld() ? GetWorld()->GetSubsystem<UPOIWorldSubsystem>() : nullptr)
	{
		Data.POIs = POI->GetInstancesArray();
	}

	Data.Batteries.Reset();
	for (const TPair<FIntVector, float>& Pair : BatteryCharges)
	{
		FSavedBattery Battery;
		Battery.Voxel = Pair.Key;
		Battery.Charge = Pair.Value;
		Data.Batteries.Add(Battery);
	}

	if (CraftingSmeltingSystem)
	{
		Data.ItemFurnace.InputID = CraftingSmeltingSystem->ItemInputID;
		Data.ItemFurnace.InputCount = CraftingSmeltingSystem->ItemInputCount;
		Data.ItemFurnace.FuelID = CraftingSmeltingSystem->ItemFuelID;
		Data.ItemFurnace.FuelCount = CraftingSmeltingSystem->ItemFuelCount;
		Data.ItemFurnace.OutputID = CraftingSmeltingSystem->ItemOutputID;
		Data.ItemFurnace.OutputCount = CraftingSmeltingSystem->ItemOutputCount;
		Data.ItemFurnace.BurnRemaining = CraftingSmeltingSystem->ItemBurnRemaining;
		Data.ItemFurnace.CookProgress = CraftingSmeltingSystem->ItemCookProgress;

		Data.Furnaces.Reset();
		for (const TPair<FIntVector, FItemFurnaceState>& Pair
			: CraftingSmeltingSystem->GetAllItemFurnaces())
		{
			FSavedItemFurnaceRecord Record;
			Record.Voxel = Pair.Key;
			Record.State.InputID = Pair.Value.InputID;
			Record.State.InputCount = Pair.Value.InputCount;
			Record.State.FuelID = Pair.Value.FuelID;
			Record.State.FuelCount = Pair.Value.FuelCount;
			Record.State.OutputID = Pair.Value.OutputID;
			Record.State.OutputCount = Pair.Value.OutputCount;
			Record.State.BurnRemaining = Pair.Value.BurnRemaining;
			Record.State.CookProgress = Pair.Value.CookProgress;
			Data.Furnaces.Add(Record);
		}
	}

	FString Error;
	if (!LamplighterSave::SaveWorldState(WorldSavePath, Data, Error))
	{
		UE_LOG(LogWorldGenerator, Warning, TEXT("WorldGenerator: world state was not saved: %s"), *Error);
		return false;
	}

	// Keep the fallback snapshot current: a later EndPlay after the pawn is destroyed must
	// preserve this state, not write an empty player record.
	LoadedSaveData = Data;
	bHasLoadedSaveData = true;
	return true;
}

void AWorldGenerator::SaveWorld()
{
	SaveWorldState();

	for (auto& Pair : ActiveChunks)
	{
		if (Pair.Value && Pair.Value->bIsModified)
		{
			SaveChunkDelta(Pair.Value);
		}
	}

	if (UEntityRecordSubsystem* Records = GetWorld()->GetSubsystem<UEntityRecordSubsystem>())
	{
		Records->SaveRecords(this);
	}
}

void AWorldGenerator::EnsureDestroySystemConfigured()
{
	if (bDestroySystemConfigured)
	{
		return;
	}

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->GetPawn())
	{
		return;
	}

	for (UActorComponent* Comp : PC->GetPawn()->GetComponents())
	{
		if (Comp && Comp->GetClass()->GetName().Contains(TEXT("DestroySystem")))
		{
			if (FProperty* DistProp = Comp->GetClass()->FindPropertyByName(TEXT("InteractionDistance")))
			{
				if (FFloatProperty* FP = CastField<FFloatProperty>(DistProp))
				{
					FP->SetPropertyValue_InContainer(Comp, BlockScale * 6.0f);
				}
				else if (FDoubleProperty* DP = CastField<FDoubleProperty>(DistProp))
				{
					DP->SetPropertyValue_InContainer(Comp, static_cast<double>(BlockScale * 6.0f));
				}
			}
			if (FProperty* TimerProp = Comp->GetClass()->FindPropertyByName(TEXT("TimeBeforeNextLTCheck")))
			{
				if (FFloatProperty* FP = CastField<FFloatProperty>(TimerProp))
				{
					FP->SetPropertyValue_InContainer(Comp, 0.02f);
				}
				else if (FDoubleProperty* DP = CastField<FDoubleProperty>(TimerProp))
				{
					DP->SetPropertyValue_InContainer(Comp, 0.02);
				}
			}
			bDestroySystemConfigured = true;
			UE_LOG(LogTemp, Log, TEXT("WorldGenerator: Configured AC_DestroySystem InteractionDistance=%.0f, TimeBeforeNextLTCheck=0.02s"), BlockScale * 6.0f);
			break;
		}
	}
}

void AWorldGenerator::EnsureDropItemBound()
{
	if (bDropItemBound)
	{
		return;
	}

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->GetPawn() || !PC->GetPawn()->InputComponent)
	{
		return;
	}

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PC->GetPawn()->InputComponent);
	if (!EIC)
	{
		return;
	}

	UInputAction* DropAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_DropItem.IA_DropItem"));
	if (!DropAction)
	{
		DropAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Inputs/Actions/IA_DropItem.IA_DropItem"));
	}

	if (DropAction)
	{
		EIC->BindAction(DropAction, ETriggerEvent::Started, this, &AWorldGenerator::HandleDropItemAction);
		bDropItemBound = true;
		UE_LOG(LogTemp, Log, TEXT("WorldGenerator: Successfully bound IA_DropItem to DropItemFromInventory"));
	}
}

void AWorldGenerator::HandleDropItemAction()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AActor* PlayerActor = PC ? PC->GetPawn() : nullptr;
	if (PlayerActor)
	{
		UQuickSlotsInventorySystem::DropItemFromInventory(PlayerActor);
	}
}

void AWorldGenerator::EnsureMeleeBound()
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->InputComponent)
	{
		return;
	}

	if (bMeleeBound
		&& MeleeController.Get() == PC
		&& MeleeInputComponent.IsValid()
		&& MeleeInputComponent.Get() == PC->InputComponent)
	{
		return;
	}

	// Bind on the controller, not the pawn: the controller's input component has
	// higher priority and can consume IA_Break so the Blueprint destroy system does
	// not mine the block behind a mob.
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PC->InputComponent);
	if (!EIC)
	{
		return;
	}

	UInputAction* BreakAction = LoadObject<UInputAction>(
		nullptr, TEXT("/Game/Input/Actions/IA_Break.IA_Break"));
	if (!BreakAction)
	{
		return;
	}

	MeleeBreakAction = BreakAction;
	MeleeController = PC;
	MeleeInputComponent = EIC;
	EIC->BindAction(BreakAction, ETriggerEvent::Started, this, &AWorldGenerator::HandleMeleeAction);
	// The Blueprint destroy graph listens to Started *and* Ongoing; consume both so a held
	// click on a mob cannot start mining.
	EIC->BindAction(BreakAction, ETriggerEvent::Triggered, this, &AWorldGenerator::HandleMeleeAction);
	bMeleeBound = true;

	UE_LOG(LogTemp, Log, TEXT("WorldGenerator: bound IA_Break Started+Triggered to player melee (controller priority)"));
}

void AWorldGenerator::UpdateMeleeInputConsumption()
{
	if (!bMeleeBound || !MeleeInputComponent.IsValid() || !MeleeBreakAction)
	{
		return;
	}

	APlayerController* PC = MeleeController.Get();
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	const bool bConsume = PlayerPawn
		&& !PC->bShowMouseCursor
		&& UPlayerVitalSystem::FindMeleeTarget(PC, PlayerPawn, 300.0f) != nullptr;

	for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding
		: MeleeInputComponent->GetActionEventBindings())
	{
		if (Binding.IsValid() && Binding->GetAction() == MeleeBreakAction.Get())
		{
			Binding->SetShouldConsume(bConsume);
		}
	}
}

void AWorldGenerator::HandleMeleeAction()
{
	APlayerController* PC = MeleeController.Get();
	if (!PC)
	{
		PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	}
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (UPlayerVitalSystem* Vitals = PlayerPawn
		? PlayerPawn->FindComponentByClass<UPlayerVitalSystem>()
		: nullptr)
	{
		Vitals->TryMeleeAttack();
	}
}

void AWorldGenerator::UpdateTargetBlockHighlight()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC)
	{
		if (BlockHighlightActor)
		{
			BlockHighlightActor->HideHighlight();
		}
		return;
	}

	APlayerCameraManager* Camera = PC->PlayerCameraManager;
	if (!Camera)
	{
		if (BlockHighlightActor)
		{
			BlockHighlightActor->HideHighlight();
		}
		return;
	}

	// Match the destroy system's InteractionDistance (BlockScale * 6.0) so the cached target
	// and the block the Blueprint trace aims at are always the same one.
	const FVector Start = Camera->GetCameraLocation();
	const FVector End = Start + (Camera->GetActorForwardVector() * (BlockScale * 6.0f));

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (BlockHighlightActor)
	{
		Params.AddIgnoredActor(BlockHighlightActor);
	}
	if (PC->GetPawn())
	{
		Params.AddIgnoredActor(PC->GetPawn());
	}

	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		if (Hit.GetActor() && Hit.GetActor()->IsA<AChunkActor>())
		{
			LastTargetedHitNormal = Hit.ImpactNormal;
			LastTargetedHitPoint = Hit.ImpactPoint;

			const FVector SamplePos = Hit.ImpactPoint - (Hit.ImpactNormal * (BlockScale * 0.25f));
			int32 BX, BY, BZ;
			WorldLocationToVoxelCoord(SamplePos, BX, BY, BZ);

			uint8 BlockID = 0;
			if (GetVoxelAt(BX, BY, BZ, BlockID) && BlockID != 0)
			{
				const FVector Center(
					(static_cast<float>(BX) + 0.5f) * BlockScale,
					(static_cast<float>(BY) + 0.5f) * BlockScale,
					(static_cast<float>(BZ) + 0.5f) * BlockScale
				);
				if (BlockHighlightActor)
				{
					BlockHighlightActor->SetTargetBlock(Center);
				}

				if (AChunkActor* HitChunk = Cast<AChunkActor>(Hit.GetActor()))
				{
					HitChunk->LastTargetedHitLocation = Hit.ImpactPoint;
					HitChunk->LastTargetedVoxelCoord = FIntVector(BX, BY, BZ);
					// X and Y are signed world coordinates: never infer "no target" from them.
					HitChunk->bHasTargetedVoxel = true;
				}
				return;
			}
		}
	}

	if (BlockHighlightActor)
	{
		BlockHighlightActor->HideHighlight();
	}
}

float AWorldGenerator::GetBlockDurabilityFromTable(const uint8 BlockID) const
{
	UDataTable* Table = BlockDataTable;
	if (!Table)
	{
		Table = Cast<UDataTable>(StaticLoadObject(UDataTable::StaticClass(), nullptr, TEXT("/Game/Data/Block_DataTable.Block_DataTable")));
	}

	if (!Table)
	{
		return 1.0f;
	}

	const UScriptStruct* RowStruct = Table->GetRowStruct();
	if (!RowStruct)
	{
		return 1.0f;
	}

	for (auto It = Table->GetRowMap().CreateConstIterator(); It; ++It)
	{
		const uint8* RowData = It.Value();
		if (!RowData) continue;

		int32 RowBlockID = -1;
		double RowDur = 1.0;
		for (TFieldIterator<FProperty> PropIt(RowStruct); PropIt; ++PropIt)
		{
			FProperty* Prop = *PropIt;
			const FString PropName = Prop->GetName();
			if (PropName.Contains(TEXT("BlockID"), ESearchCase::IgnoreCase))
			{
				if (FIntProperty* IP = CastField<FIntProperty>(Prop))
					RowBlockID = IP->GetPropertyValue_InContainer(RowData);
				else if (FByteProperty* BP = CastField<FByteProperty>(Prop))
					RowBlockID = BP->GetPropertyValue_InContainer(RowData);
			}
			else if (PropName.Contains(TEXT("Durability"), ESearchCase::IgnoreCase))
			{
				if (FDoubleProperty* DP = CastField<FDoubleProperty>(Prop))
					RowDur = DP->GetPropertyValue_InContainer(RowData);
				else if (FFloatProperty* FP = CastField<FFloatProperty>(Prop))
					RowDur = FP->GetPropertyValue_InContainer(RowData);
			}
		}

		if (RowBlockID == static_cast<int32>(BlockID))
		{
			return FMath::Max(0.05f, static_cast<float>(RowDur));
		}
	}

	return 1.0f;
}

float AWorldGenerator::GetBlockBreakTimeAtVoxel(const FIntVector& VoxelCoord, const float MiningForce) const
{
	uint8 BlockID = static_cast<uint8>(EBlockType::Air);
	if (!GetVoxelAt(VoxelCoord.X, VoxelCoord.Y, VoxelCoord.Z, BlockID) || BlockID == static_cast<uint8>(EBlockType::Air))
	{
		return 1.0f;
	}

	float Force = MiningForce;
	if (Force <= 0.0f)
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (PC && PC->GetPawn())
		{
			if (UBaublesSystem* Baubles = PC->GetPawn()->FindComponentByClass<UBaublesSystem>())
			{
				Force = Baubles->GetBestMiningForce(BlockID);
			}
		}
	}
	const float BestToolForce = GetToolMiningForce();
	if (Force <= 1.0f) // hand force is the fallback; a passed lower force still outranks "nothing"
	{
		Force = BestToolForce;
	}
	Force = FMath::Max(Force, 0.01f);

	const float Durability = GetBlockDurabilityFromTable(BlockID);
	return UMiningQueueSystem::CalculateBreakTime(Durability, Force);
}

void AWorldGenerator::HandleBlockMiningCompleted(const FIntVector& VoxelCoord, uint8 BlockID)
{
	OnBlockMiningCompleted.Broadcast(VoxelCoord, BlockID);
}

ABlockCrackActor* AWorldGenerator::SpawnOrGetCrackOverlay(const FIntVector& VoxelCoord, const uint8 BlockID)
{
	TWeakObjectPtr<ABlockCrackActor>& Entry = BlockCrackOverlays.FindOrAdd(VoxelCoord);
	if (Entry.IsValid())
	{
		return Entry.Get();
	}

	const FVector Center(
		(static_cast<float>(VoxelCoord.X) + 0.5f) * BlockScale,
		(static_cast<float>(VoxelCoord.Y) + 0.5f) * BlockScale,
		(static_cast<float>(VoxelCoord.Z) + 0.5f) * BlockScale);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABlockCrackActor* Overlay = GetWorld()->SpawnActor<ABlockCrackActor>(
		ABlockCrackActor::StaticClass(), Center, FRotator::ZeroRotator, SpawnParams);
	if (!Overlay)
	{
		return nullptr;
	}

	Overlay->InitializeCrackOverlay(VoxelCoord, BlockID, BlockScale, Center);
	Entry = Overlay;
	return Overlay;
}

bool AWorldGenerator::ShouldKeepCrackOverlay(const FIntVector& OverlayVoxel, const FIntVector& ActiveVoxel)
{
	// One block is mined at a time (BP_HorrorCharacter reports a single target per tick), so an
	// overlay on any other voxel belongs to a target the player has already looked away from.
	return OverlayVoxel == ActiveVoxel;
}

void AWorldGenerator::UpdateCrackMining(const FIntVector& VoxelCoord, const float Progress01)
{
	// Drop overlays left on other voxels so switching target mid-hold does not stack cracks.
	for (auto It = BlockCrackOverlays.CreateIterator(); It; ++It)
	{
		if (ShouldKeepCrackOverlay(It.Key(), VoxelCoord))
		{
			continue;
		}

		if (ABlockCrackActor* Stale = It.Value().Get())
		{
			Stale->DestroyCrackOverlay();
		}
		It.RemoveCurrent();
	}

	uint8 BlockID = static_cast<uint8>(EBlockType::Air);
	if (!GetVoxelAt(VoxelCoord.X, VoxelCoord.Y, VoxelCoord.Z, BlockID)
		|| BlockID == static_cast<uint8>(EBlockType::Air)
		|| BlockID == static_cast<uint8>(EBlockType::Bedrock))
	{
		// Nothing breakable here (out of chunks, air, or bedrock): destroy and drop any overlay at this spot.
		if (TWeakObjectPtr<ABlockCrackActor>* Existing = BlockCrackOverlays.Find(VoxelCoord))
		{
			if (ABlockCrackActor* Stale = Existing->Get())
			{
				Stale->DestroyCrackOverlay();
			}
			BlockCrackOverlays.Remove(VoxelCoord);
		}
		return;
	}

	ABlockCrackActor* Overlay = SpawnOrGetCrackOverlay(VoxelCoord, BlockID);
	if (Overlay && Overlay->UpdateCrackStage(FMath::Clamp(Progress01, 0.0f, 1.0f)))
	{
		OnCrackStageChanged.Broadcast(VoxelCoord, Overlay->CurrentStage);
	}
}

void AWorldGenerator::ClearCrackMining()
{
	for (auto It = BlockCrackOverlays.CreateIterator(); It; ++It)
	{
		if (ABlockCrackActor* Overlay = It.Value().Get())
		{
			Overlay->DestroyCrackOverlay();
		}
		It.RemoveCurrent();
	}
}

int32 AWorldGenerator::GetMaxQueueSlots() const
{
	return MiningQueueSystem ? MiningQueueSystem->GetMaxQueueSlots() : 1;
}

float AWorldGenerator::GetToolMiningForce() const
{
	return MiningQueueSystem ? MiningQueueSystem->GetToolMiningForce() : 1.0f;
}

void AWorldGenerator::SetToolTier(EToolTier NewTier)
{
	CurrentToolTier = NewTier;
	if (MiningQueueSystem)
	{
		MiningQueueSystem->SetToolTier(NewTier);
	}
	UE_LOG(LogTemp, Log, TEXT("WorldGenerator: Tool Tier updated to %d. Max Queue Slots: %d, Mining Force: %.1f"),
		static_cast<int32>(NewTier), GetMaxQueueSlots(), GetToolMiningForce());
}

bool AWorldGenerator::QueueBlockBreakAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ, float MiningForceOverride)
{
	uint8 BlockID = 0;
	if (!GetVoxelAt(VoxelX, VoxelY, VoxelZ, BlockID) || BlockID == 0 || BlockID == static_cast<uint8>(EBlockType::Bedrock))
	{
		return false;
	}

	// Broadcast a swing/strike event for Blueprint consumers (tool animation, per-hit dig sound).
	// Fired for every attack on a valid target, before the queue attempt, mirroring vanilla's LMB swing.
	{
		const FVector BlockCenter(
			(static_cast<float>(VoxelX) + 0.5f) * BlockScale,
			(static_cast<float>(VoxelY) + 0.5f) * BlockScale,
			(static_cast<float>(VoxelZ) + 0.5f) * BlockScale);
		OnToolStrike.Broadcast(FIntVector(VoxelX, VoxelY, VoxelZ), BlockID, BlockCenter);
	}

	// Query durability from BlockDataTable
	float Durability = 1.0f;
	if (BlockDataTable)
	{
		const UScriptStruct* RowStruct = BlockDataTable->GetRowStruct();
		if (RowStruct)
		{
			for (auto It = BlockDataTable->GetRowMap().CreateConstIterator(); It; ++It)
			{
				const uint8* RowData = It.Value();
				if (!RowData) continue;

				int32 RowBlockID = -1;
				double RowDur = 1.0;
				for (TFieldIterator<FProperty> PropIt(RowStruct); PropIt; ++PropIt)
				{
					FProperty* Prop = *PropIt;
					const FString PropName = Prop->GetName();
					if (PropName.Contains(TEXT("BlockID"), ESearchCase::IgnoreCase))
					{
						if (FIntProperty* IP = CastField<FIntProperty>(Prop))
							RowBlockID = IP->GetPropertyValue_InContainer(RowData);
						else if (FByteProperty* BP = CastField<FByteProperty>(Prop))
							RowBlockID = BP->GetPropertyValue_InContainer(RowData);
					}
					else if (PropName.Contains(TEXT("Durability"), ESearchCase::IgnoreCase))
					{
						if (FDoubleProperty* DP = CastField<FDoubleProperty>(Prop))
							RowDur = DP->GetPropertyValue_InContainer(RowData);
						else if (FFloatProperty* FP = CastField<FFloatProperty>(Prop))
							RowDur = FP->GetPropertyValue_InContainer(RowData);
					}
				}

				if (RowBlockID == static_cast<int32>(BlockID))
				{
					Durability = FMath::Max(0.05f, static_cast<float>(RowDur));
					break;
				}
			}
		}
	}

	if (MiningQueueSystem)
	{
		// If no explicit override is provided, query the player's BaublesSystem for the specialized tool's mining force
		if (MiningForceOverride <= 0.0f)
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			if (PC && PC->GetPawn())
			{
				if (UBaublesSystem* Baubles = PC->GetPawn()->FindComponentByClass<UBaublesSystem>())
				{
					MiningForceOverride = Baubles->GetBestMiningForce(BlockID);
				}
			}
		}

		const bool bQueued = MiningQueueSystem->QueueBlock(FIntVector(VoxelX, VoxelY, VoxelZ), BlockID, Durability, MiningForceOverride);
		ActiveMiningTasks = MiningQueueSystem->GetActiveMiningTasks();
		return bQueued;
	}

	return false;
}

bool AWorldGenerator::QueueBlockBreakAtLocation(const FVector& HitLocation, float MiningForceOverride)
{
	int32 VX, VY, VZ;
	WorldLocationToVoxelCoord(HitLocation, VX, VY, VZ);
	return QueueBlockBreakAtVoxel(VX, VY, VZ, MiningForceOverride);
}

int32 AWorldGenerator::GetMiningQueueCount() const
{
	return MiningQueueSystem ? MiningQueueSystem->GetQueueCount() : 0;
}

TArray<FMiningTask> AWorldGenerator::GetActiveMiningTasks() const
{
	return MiningQueueSystem ? MiningQueueSystem->GetActiveMiningTasks() : TArray<FMiningTask>();
}

bool AWorldGenerator::CanCraftTool(EToolTier DesiredTier) const
{
	return CraftingSmeltingSystem ? CraftingSmeltingSystem->CanCraftTool(CurrentToolTier, DesiredTier) : false;
}

bool AWorldGenerator::CraftTool(EToolTier DesiredTier, FString& OutMessage)
{
	if (!CraftingSmeltingSystem)
	{
		OutMessage = TEXT("Crafting system not initialized.");
		return false;
	}

	const bool bCrafted = CraftingSmeltingSystem->CraftTool(CurrentToolTier, DesiredTier, OutMessage);
	if (bCrafted && MiningQueueSystem)
	{
		MiningQueueSystem->SetToolTier(CurrentToolTier);
	}
	return bCrafted;
}

float AWorldGenerator::GetFuelBurnDuration(uint8 FuelBlockID)
{
	return UCraftingSmeltingSystem::GetFuelBurnDuration(FuelBlockID);
}

bool AWorldGenerator::SmeltItem(uint8 InputBlockID, uint8 FuelBlockID, uint8& OutResultBlockID, FString& OutMessage)
{
	if (!CraftingSmeltingSystem)
	{
		OutMessage = TEXT("Smelting system not initialized.");
		OutResultBlockID = 0;
		return false;
	}

	return CraftingSmeltingSystem->SmeltItem(InputBlockID, FuelBlockID, OutResultBlockID, OutMessage);
}

bool AWorldGenerator::SmeltItemById(
	const int32 InputItemID,
	const int32 FuelItemID,
	int32& OutItemID,
	FString& OutMessage)
{
	if (!CraftingSmeltingSystem)
	{
		OutMessage = TEXT("Smelting system not initialized.");
		OutItemID = 0;
		return false;
	}

	return CraftingSmeltingSystem->SmeltItemById(InputItemID, FuelItemID, OutItemID, OutMessage);
}

uint8 AWorldGenerator::GetTargetedBlockType() const
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return 0;
	}

	const FVector Start = PC->PlayerCameraManager->GetCameraLocation();
	const FVector End = Start + (PC->PlayerCameraManager->GetActorForwardVector() * (BlockScale * 5.5f));

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (BlockHighlightActor)
	{
		Params.AddIgnoredActor(BlockHighlightActor);
	}
	if (PC->GetPawn())
	{
		Params.AddIgnoredActor(PC->GetPawn());
	}

	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		if (Hit.GetActor() && Hit.GetActor()->IsA<AChunkActor>())
		{
			const FVector SamplePos = Hit.ImpactPoint - (Hit.ImpactNormal * (BlockScale * 0.25f));
			int32 BX, BY, BZ;
			WorldLocationToVoxelCoord(SamplePos, BX, BY, BZ);
			uint8 BlockID = 0;
			if (GetVoxelAt(BX, BY, BZ, BlockID))
			{
				return BlockID;
			}
		}
	}
	return 0;
}

bool AWorldGenerator::ServiceFurnaceFromInventory(AActor* Player, const int32 MaxLoad)
{
	if (!CraftingSmeltingSystem || !Player || MaxLoad <= 0)
	{
		return false;
	}

	bool bChanged = false;

	// 1. Collect cooked output; restore anything the inventory could not accept.
	int32 OutItemID = 0;
	int32 OutCount = 0;
	if (CraftingSmeltingSystem->TakeItemFurnaceOutput(OutItemID, OutCount))
	{
		int32 Remaining = 0;
		UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
			Player, OutItemID, OutCount, Remaining);
		if (Remaining > 0)
		{
			CraftingSmeltingSystem->AddItemFurnaceOutput(OutItemID, Remaining);
		}
		bChanged = bChanged || Remaining < OutCount;
	}

	// 2. Load smeltable ore and fuel from the quick slots, capped per interaction.
	TArray<FQuickSlotData> Slots = UQuickSlotsInventorySystem::GetAllQuickSlots();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		FQuickSlotData Slot = Slots[Index];
		if (Slot.IsEmpty() || Slot.ItemID <= 0)
		{
			continue;
		}

		const int32 ItemID = Slot.ItemID;
		const bool bSmeltable = UCraftingSmeltingSystem::GetSmeltResultItem(ItemID) != 0;
		const bool bFuel = UCraftingSmeltingSystem::IsValidFuelItem(ItemID);
		int32 Moved = 0;

		if (bSmeltable
			&& (CraftingSmeltingSystem->ItemInputCount == 0
				|| CraftingSmeltingSystem->ItemInputID == ItemID))
		{
			Moved = FMath::Min(MaxLoad, Slot.ItemCount);
			if (Moved > 0 && CraftingSmeltingSystem->LoadItemFurnaceInput(ItemID, Moved))
			{
				Slot.ItemCount -= Moved;
				if (Slot.ItemCount <= 0)
				{
					Slot.ItemID = 0;
					Slot.BlockID = 0;
					Slot.ItemCount = 0;
				}
				UQuickSlotsInventorySystem::SetQuickSlotData(Index, Slot);
				bChanged = true;
				continue;
			}
		}

		if (bFuel
			&& (CraftingSmeltingSystem->ItemFuelCount == 0
				|| CraftingSmeltingSystem->ItemFuelID == ItemID))
		{
			Moved = FMath::Min(MaxLoad, Slot.ItemCount);
			if (Moved > 0 && CraftingSmeltingSystem->LoadItemFurnaceFuel(ItemID, Moved))
			{
				Slot.ItemCount -= Moved;
				if (Slot.ItemCount <= 0)
				{
					Slot.ItemID = 0;
					Slot.BlockID = 0;
					Slot.ItemCount = 0;
				}
				UQuickSlotsInventorySystem::SetQuickSlotData(Index, Slot);
				bChanged = true;
			}
		}
	}

	return bChanged;
}

bool AWorldGenerator::ServiceFurnaceFromInventoryAtVoxel(
	AActor* Player, const FIntVector& Voxel, const int32 MaxLoad)
{
	if (!CraftingSmeltingSystem || !Player || MaxLoad <= 0)
	{
		return false;
	}

	FItemFurnaceState& State = CraftingSmeltingSystem->FindOrCreateItemFurnace(Voxel);
	bool bChanged = false;

	// 1. Collect cooked output; restore anything the inventory could not accept.
	int32 OutItemID = 0;
	int32 OutCount = 0;
	if (CraftingSmeltingSystem->TakeItemFurnaceOutput(State, OutItemID, OutCount))
	{
		int32 Remaining = 0;
		UQuickSlotsInventorySystem::TryAddItemToPlayerInventoryById(
			Player, OutItemID, OutCount, Remaining);
		if (Remaining > 0)
		{
			CraftingSmeltingSystem->AddItemFurnaceOutput(State, OutItemID, Remaining);
		}
		bChanged = bChanged || Remaining < OutCount;
	}

	// 2. Load smeltable ore and fuel from the quick slots, capped per interaction.
	TArray<FQuickSlotData> Slots = UQuickSlotsInventorySystem::GetAllQuickSlots();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		FQuickSlotData Slot = Slots[Index];
		if (Slot.IsEmpty() || Slot.ItemID <= 0)
		{
			continue;
		}

		const int32 ItemID = Slot.ItemID;
		const bool bSmeltable = UCraftingSmeltingSystem::GetSmeltResultItem(ItemID) != 0;
		const bool bFuel = UCraftingSmeltingSystem::IsValidFuelItem(ItemID);
		int32 Moved = 0;

		if (bSmeltable
			&& (State.InputCount == 0 || State.InputID == ItemID))
		{
			Moved = FMath::Min(MaxLoad, Slot.ItemCount);
			if (Moved > 0 && CraftingSmeltingSystem->LoadItemFurnaceInput(State, ItemID, Moved))
			{
				Slot.ItemCount -= Moved;
				if (Slot.ItemCount <= 0)
				{
					Slot.ItemID = 0;
					Slot.BlockID = 0;
					Slot.ItemCount = 0;
				}
				UQuickSlotsInventorySystem::SetQuickSlotData(Index, Slot);
				bChanged = true;
				continue;
			}
		}

		if (bFuel
			&& (State.FuelCount == 0 || State.FuelID == ItemID))
		{
			Moved = FMath::Min(MaxLoad, Slot.ItemCount);
			if (Moved > 0 && CraftingSmeltingSystem->LoadItemFurnaceFuel(State, ItemID, Moved))
			{
				Slot.ItemCount -= Moved;
				if (Slot.ItemCount <= 0)
				{
					Slot.ItemID = 0;
					Slot.BlockID = 0;
					Slot.ItemCount = 0;
				}
				UQuickSlotsInventorySystem::SetQuickSlotData(Index, Slot);
				bChanged = true;
			}
		}
	}

	return bChanged;
}

bool AWorldGenerator::LootPOIContainerAtVoxel(const FIntVector& Voxel, AActor* Player)
{
	UPOIWorldSubsystem* POI = GetWorld() ? GetWorld()->GetSubsystem<UPOIWorldSubsystem>() : nullptr;
	FName ContainerId = NAME_None;
	TArray<FPOIItemStack> Loot;
	if (!POI || !POI->TryLootContainerAtVoxel(Voxel, Player, ContainerId, Loot))
	{
		return false;
	}

	int32 TotalItems = 0;
	for (const FPOIItemStack& Stack : Loot)
	{
		TotalItems += Stack.Count;
	}
	OnPOIContainerLooted.Broadcast(ContainerId, TotalItems);
	return true;
}

bool AWorldGenerator::TakePOIContainerStackAtVoxel(
	const FIntVector& Voxel,
	AActor* Player,
	const int32 StackIndex,
	FName& OutContainerId,
	FPOIItemStack& OutTaken,
	int32& OutRemainingStacks)
{
	UPOIWorldSubsystem* POI = GetWorld() ? GetWorld()->GetSubsystem<UPOIWorldSubsystem>() : nullptr;
	if (!POI || !POI->TakeContainerStackAtVoxel(
		Voxel, Player, StackIndex, OutContainerId, OutTaken, OutRemainingStacks))
	{
		return false;
	}

	OnPOIContainerLooted.Broadcast(OutContainerId, OutTaken.Count);
	return true;
}

bool AWorldGenerator::InteractWithTargetBlock()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->GetPawn() || !PC->PlayerCameraManager)
	{
		return false;
	}

	const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
	const FVector PawnLoc = PC->GetPawn()->GetActorLocation();
	const FVector Forward = PC->PlayerCameraManager->GetActorForwardVector();

	// Player must be within 4 blocks of the target block
	const float MaxInteractDistance = BlockScale * 4.5f;

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (BlockHighlightActor)
	{
		Params.AddIgnoredActor(BlockHighlightActor);
	}
	Params.AddIgnoredActor(PC->GetPawn());

	if (GetWorld()->LineTraceSingleByChannel(Hit, CamLoc, CamLoc + (Forward * MaxInteractDistance), ECC_WorldStatic, Params))
	{
		if (Hit.GetActor() && Hit.GetActor()->IsA<AChunkActor>())
		{
			const float DistToPlayer = FVector::Dist(Hit.ImpactPoint, PawnLoc);
			if (DistToPlayer > MaxInteractDistance)
			{
				return false;
			}

			const FVector SamplePos = Hit.ImpactPoint - (Hit.ImpactNormal * (BlockScale * 0.25f));
			int32 BX, BY, BZ;
			WorldLocationToVoxelCoord(SamplePos, BX, BY, BZ);

			uint8 BlockID = 0;
			if (GetVoxelAt(BX, BY, BZ, BlockID))
			{
				if (BlockID == static_cast<uint8>(EBlockType::Crafting_Table) || BlockID == 15)
				{
					UE_LOG(LogTemp, Log, TEXT("WorldGenerator: Interacted with Crafting Table at (%d, %d, %d)"), BX, BY, BZ);
					if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
					{
						if (UCraftingWidget* Crafting = GameplayPC->GetCraftingWidget())
						{
							Crafting->ShowCraftingTable(this);
						}
					}
					OnCraftingTableOpened.Broadcast();
					return true;
				}
				else if (BlockID == static_cast<uint8>(EBlockType::Furnace) || BlockID == 16)
				{
					const FIntVector FurnaceVoxel(BX, BY, BZ);
					const bool bServiced = ServiceFurnaceFromInventoryAtVoxel(
						PC->GetPawn(), FurnaceVoxel);
					if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
					{
						if (UFurnaceWidget* Furnace = GameplayPC->GetFurnaceWidget())
						{
							Furnace->ShowFurnace(this, FurnaceVoxel);
						}
					}
					UE_LOG(LogTemp, Log,
						TEXT("WorldGenerator: Interacted with Furnace at (%d, %d, %d); native service=%d"),
						BX, BY, BZ, bServiced ? 1 : 0);
					OnFurnaceOpened.Broadcast();
					return true;
				}
				else if (BlockID == static_cast<uint8>(EBlockType::Barrel) || BlockID == 20)
				{
					const FIntVector ContainerVoxel(BX, BY, BZ);
					UPOIWorldSubsystem* POI = GetWorld()->GetSubsystem<UPOIWorldSubsystem>();
					FName ContainerId = NAME_None;
					TArray<FPOIItemStack> Contents;
					if (POI && POI->GetContainerContentsAtVoxel(ContainerVoxel, ContainerId, Contents))
					{
						if (AGameplayPlayerController* GameplayPC = Cast<AGameplayPlayerController>(PC))
						{
							if (UContainerWidget* Container = GameplayPC->GetContainerWidget())
							{
								Container->ShowContainer(this, ContainerVoxel, ContainerId, Contents);
								return true;
							}
						}

						// Headless/fallback: no panel, loot immediately.
						if (LootPOIContainerAtVoxel(ContainerVoxel, PC->GetPawn()))
						{
							UE_LOG(LogTemp, Log,
								TEXT("WorldGenerator: looted POI container %s at (%d, %d, %d) without a panel"),
								*ContainerId.ToString(), BX, BY, BZ);
							return true;
						}
					}

					UE_LOG(LogTemp, Log,
						TEXT("WorldGenerator: barrel at (%d, %d, %d) is not a POI container or is already looted"),
						BX, BY, BZ);
					return false;
				}
			}
		}
	}
	return false;
}
