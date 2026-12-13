#include "UI/GameplayPlayerController.h"

#include "Camera/PlayerCameraManager.h"
#include "Combat/CombatCameraShake.h"
#include "Combat/CombatCueRules.h"
#include "Combat/CombatCueSubsystem.h"
#include "Combat/DeathPipelineSubsystem.h"
#include "Components/InputComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PlayerVitalSystem.h"
#include "UI/CombatFeedbackWidget.h"
#include "UI/ContainerWidget.h"
#include "UI/CraftingWidget.h"
#include "UI/FurnaceWidget.h"
#include "UI/QuickSlotsWidget.h"
#include "UI/ReticleWidget.h"
#include "UI/GameSettingsSubsystem.h"
#include "WorldGenerator.h"
#include "VoxelPlacementRules.h"
#include "QuickSlotsInventorySystem.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

AGameplayPlayerController::AGameplayPlayerController()
{
	bShowMouseCursor = false;
}

void AGameplayPlayerController::BeginPlay()
{
	Super::BeginPlay();

	UE_LOG(LogTemp, Log, TEXT("GameplayPlayerController: BeginPlay called"));

	// Widgets and local input modes only exist on a local controller. Dedicated servers and
	// automation controllers must not create UI.
	if (!IsLocalController())
	{
		return;
	}

	// Ensure input mode is GameOnly (the menu leaves it in UI-only).
	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;

	// Add IMC_UI to the enhanced input subsystem.
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/Input/IMC_UI.IMC_UI")))
			{
				Subsystem->AddMappingContext(IMC, 100);
				UE_LOG(LogTemp, Log, TEXT("GameplayPlayerController: IMC_UI added successfully"));
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("GameplayPlayerController: failed to load IMC_UI"));
			}
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("GameplayPlayerController: no EnhancedInput subsystem"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("GameplayPlayerController: no local player"));
	}

	// Pre-create the pause widget (hidden).
	PauseWidget = CreateWidget<UPauseWidget>(this, UPauseWidget::StaticClass());
	if (PauseWidget)
	{
		PauseWidget->OnResumeRequested.AddDynamic(this, &AGameplayPlayerController::HandlePauseWidgetResume);
		PauseWidget->OnSettingsRequested.AddDynamic(this, &AGameplayPlayerController::HandlePauseWidgetSettings);
		PauseWidget->OnQuitRequested.AddDynamic(this, &AGameplayPlayerController::HandlePauseWidgetQuit);
		PauseWidget->AddToViewport(50);
		PauseWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	SettingsWidget = CreateWidget<USettingsWidget>(this, USettingsWidget::StaticClass());
	if (SettingsWidget)
	{
		SettingsWidget->OnBackRequested.AddDynamic(this, &AGameplayPlayerController::HandlePauseWidgetSettings);
		SettingsWidget->AddToViewport(60);
		SettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	InventoryWidget = CreateWidget<UInventoryWidget>(this, UInventoryWidget::StaticClass());
	if (InventoryWidget)
	{
		InventoryWidget->AddToViewport(40);
		InventoryWidget->SetVisibility(ESlateVisibility::Collapsed);
		InventoryWidget->OnClosed.AddDynamic(this, &AGameplayPlayerController::HandleInventoryClosed);
	}

	FurnaceWidget = CreateWidget<UFurnaceWidget>(this, UFurnaceWidget::StaticClass());
	if (FurnaceWidget)
	{
		FurnaceWidget->AddToViewport(45);
		FurnaceWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	ContainerWidget = CreateWidget<UContainerWidget>(this, UContainerWidget::StaticClass());
	if (ContainerWidget)
	{
		ContainerWidget->AddToViewport(44);
		ContainerWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	CraftingWidget = CreateWidget<UCraftingWidget>(this, UCraftingWidget::StaticClass());
	if (CraftingWidget)
	{
		CraftingWidget->AddToViewport(46);
		CraftingWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	QuickSlotsWidget = CreateWidget<UQuickSlotsWidget>(this, UQuickSlotsWidget::StaticClass());
	if (QuickSlotsWidget)
	{
		// Above the world and the legacy Blueprint HUD, below the interactive panels.
		QuickSlotsWidget->AddToViewport(30);
	}

	ReticleWidget = CreateWidget<UReticleWidget>(this, UReticleWidget::StaticClass());
	if (ReticleWidget)
	{
		ReticleWidget->AddToViewport(31);
	}

	CombatFeedbackWidget = CreateWidget<UCombatFeedbackWidget>(this, UCombatFeedbackWidget::StaticClass());
	if (CombatFeedbackWidget)
	{
		// Above the Blueprint HUD, horror overlay and pause/settings widgets: the death screen
		// must never be hidden by content that happens to use a higher default Z-order.
		// AddToViewport uses a full-screen slot by default. Do not call SetPositionInViewport
		// or SetDesiredSizeInViewport here: those replace the slot with an auto-sized one and
		// collapse the overlay into the top-left corner.
		CombatFeedbackWidget->AddToViewport(10000);
		BindCombatFeedback();

		// BeginPlay can run before the pawn possession, and OnPossess can run before the widget
		// exists. Retry until the vitals component is available, then stop.
		if (!bCombatFeedbackBound)
		{
			GetWorld()->GetTimerManager().SetTimer(
				CombatBindTimerHandle,
				this,
				&AGameplayPlayerController::BindCombatFeedback,
				0.5f,
				true);
		}
	}
}

void AGameplayPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (IsLocalController())
	{
		BindCombatFeedback();
	}
}

void AGameplayPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CombatBindTimerHandle);
	}
	if (UPlayerVitalSystem* Vitals = BoundVitals.Get())
	{
		Vitals->OnPlayerDamaged.RemoveDynamic(this, &AGameplayPlayerController::HandlePlayerDamaged);
	}
	BoundVitals.Reset();
	Super::EndPlay(EndPlayReason);
}

UDeathPipelineSubsystem* AGameplayPlayerController::GetDeathPipeline() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<UDeathPipelineSubsystem>() : nullptr;
}

UCombatCueSubsystem* AGameplayPlayerController::GetCombatCues() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<UCombatCueSubsystem>() : nullptr;
}

void AGameplayPlayerController::HandlePlayerDamaged(const EDamageType DamageType, const float Amount)
{
	if (!IsLocalController() || Amount <= 0.0f)
	{
		return;
	}

	float ShakeScale = LamplighterCombat::MakeCueSpec(DamageType).ShakeScale;
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (const UGameSettingsSubsystem* Settings = GameInstance->GetSubsystem<UGameSettingsSubsystem>())
		{
			ShakeScale *= Settings->GetCameraShake();
		}
	}

	LastCameraShakeScale = ShakeScale;
	if (ShakeScale > 0.01f && PlayerCameraManager)
	{
		PlayerCameraManager->StartCameraShake(UCombatCameraShake::StaticClass(), ShakeScale);
	}
}

void AGameplayPlayerController::BindCombatFeedback()
{
	if (!CombatFeedbackWidget)
	{
		return;
	}

	APawn* PlayerPawn = GetPawn();
	UPlayerVitalSystem* Vitals = PlayerPawn
		? PlayerPawn->FindComponentByClass<UPlayerVitalSystem>()
		: nullptr;
	if (!Vitals)
	{
		return;
	}

	if (BoundVitals.Get() != Vitals)
	{
		if (UPlayerVitalSystem* Previous = BoundVitals.Get())
		{
			Previous->OnPlayerDamaged.RemoveDynamic(this, &AGameplayPlayerController::HandlePlayerDamaged);
		}
		Vitals->OnPlayerDamaged.AddDynamic(this, &AGameplayPlayerController::HandlePlayerDamaged);
		BoundVitals = Vitals;
	}

	CombatFeedbackWidget->BindToVitals(Vitals);
	bCombatFeedbackBound = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CombatBindTimerHandle);
	}
}

void AGameplayPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UE_LOG(LogTemp, Log, TEXT("GameplayPlayerController: SetupInputComponent called"));

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent))
	{
		UE_LOG(LogTemp, Log, TEXT("GameplayPlayerController: EnhancedInputComponent found"));

		// Add gameplay input contexts here (in case Blueprint's BeginPlay doesn't fire during travel).
		if (ULocalPlayer* LP = GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				const TCHAR* Contexts[] = {
					TEXT("/Game/Input/IMC_Default.IMC_Default"),
					TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook"),
					TEXT("/Game/Variant_Horror/Input/IMC_Horror.IMC_Horror"),
					TEXT("/Game/Input/IMC_UI.IMC_UI")
				};
				for (const TCHAR* Path : Contexts)
				{
					if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(nullptr, Path))
					{
						Subsystem->AddMappingContext(IMC, 0);
						UE_LOG(LogTemp, Log, TEXT("GameplayPlayerController: added mapping context %s"), Path);
					}
					else
					{
						UE_LOG(LogTemp, Warning, TEXT("GameplayPlayerController: failed to load %s"), Path);
					}
				}
			}
		}

		if (UInputAction* PauseAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_PauseMenu.IA_PauseMenu")))
		{
			EIC->BindAction(PauseAction, ETriggerEvent::Started, this, &AGameplayPlayerController::HandlePausePressed);
		}

		if (UInputAction* InventoryAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_Inventory.IA_Inventory")))
		{
			EIC->BindAction(InventoryAction, ETriggerEvent::Started, this, &AGameplayPlayerController::HandleInventoryPressed);
		}

		if (UInputAction* PlaceAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_PlaceBlock.IA_PlaceBlock")))
		{
			EIC->BindAction(PlaceAction, ETriggerEvent::Started, this, &AGameplayPlayerController::HandlePlacePressed);
		}

		if (UInputAction* SwitchItemAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_SwitchItem.IA_SwitchItem")))
		{
			EIC->BindAction(SwitchItemAction, ETriggerEvent::Triggered, this, &AGameplayPlayerController::HandleSwitchItem);
		}
	}

	// Raw number keys: the native quick-slot HUD owns selection, even when the legacy Blueprint
	// widget is hidden. BindKey is safe alongside Enhanced Input because 1-9 are not mapped.
	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot1);
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot2);
	InputComponent->BindKey(EKeys::Three, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot3);
	InputComponent->BindKey(EKeys::Four, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot4);
	InputComponent->BindKey(EKeys::Five, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot5);
	InputComponent->BindKey(EKeys::Six, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot6);
	InputComponent->BindKey(EKeys::Seven, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot7);
	InputComponent->BindKey(EKeys::Eight, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot8);
	InputComponent->BindKey(EKeys::Nine, IE_Pressed, this, &AGameplayPlayerController::HandleQuickSlot9);

	// Placement: right mouse button. IA_PlaceBlock is not mapped in any IMC, so the retired
	// Blueprint placement graph had no trigger; the C++ pipeline owns placement now.
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AGameplayPlayerController::HandlePlacePressed);
}

void AGameplayPlayerController::HandlePausePressed()
{
	if (bIsPaused)
	{
		HidePauseMenu();
	}
	else
	{
		ShowPauseMenu();
	}
}

void AGameplayPlayerController::ShowPauseMenu()
{
	bIsPaused = true;
	bShowMouseCursor = true;

	if (PauseWidget)
	{
		PauseWidget->SetVisibility(ESlateVisibility::Visible);
	}

	FInputModeUIOnly InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);

	if (PauseWidget)
	{
		PauseWidget->SetFocus();
	}

	// Defer SetPause to avoid re-entrancy during input handling.
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		SetPause(true);
	}));
}

void AGameplayPlayerController::HidePauseMenu()
{
	bIsPaused = false;
	bShowMouseCursor = false;

	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		SetPause(false);
	}));

	if (PauseWidget)
	{
		PauseWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (SettingsWidget)
	{
		SettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
}

void AGameplayPlayerController::HandlePauseWidgetResume()
{
	HidePauseMenu();
}

void AGameplayPlayerController::HandlePauseWidgetSettings()
{
	// Toggle settings from pause menu.
	if (SettingsWidget)
	{
		if (SettingsWidget->GetVisibility() == ESlateVisibility::Visible)
		{
			SettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			SettingsWidget->SetVisibility(ESlateVisibility::Visible);
		}
	}
}

void AGameplayPlayerController::HandlePauseWidgetQuit()
{
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void AGameplayPlayerController::ToggleInventory()
{
	HandleInventoryPressed();
}

void AGameplayPlayerController::DebugPauseMenu()
{
	if (PauseWidget)
	{
		PauseWidget->SetVisibility(ESlateVisibility::Visible);
	}
	if (SettingsWidget)
	{
		SettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void AGameplayPlayerController::DebugSettingsPanel()
{
	if (PauseWidget)
	{
		PauseWidget->SetVisibility(ESlateVisibility::Visible);
	}
	if (SettingsWidget)
	{
		SettingsWidget->SetVisibility(ESlateVisibility::Visible);
	}

	// Keep the world ticking, but route input to the UI so the bench can open dropdowns.
	bShowMouseCursor = true;
	FInputModeUIOnly InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
}

void AGameplayPlayerController::HandleInventoryPressed()
{
	if (bInventoryOpen)
	{
		HideInventory();
	}
	else
	{
		ShowInventory();
	}
}

void AGameplayPlayerController::HandleInventoryClosed()
{
	if (bInventoryOpen)
	{
		HideInventory();
	}
}

void AGameplayPlayerController::ShowInventory()
{
	bInventoryOpen = true;
	bShowMouseCursor = true;

	if (InventoryWidget)
	{
		InventoryWidget->SetVisibility(ESlateVisibility::Visible);
		InventoryWidget->RefreshFromInventory();
	}

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	if (InventoryWidget)
	{
		InputMode.SetWidgetToFocus(InventoryWidget->TakeWidget());
	}
	SetInputMode(InputMode);
}

void AGameplayPlayerController::HideInventory()
{
	bInventoryOpen = false;
	bShowMouseCursor = false;

	if (InventoryWidget)
	{
		InventoryWidget->ReturnHandGridToInventory();
		InventoryWidget->ReturnHeldStack();
		InventoryWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
}

void AGameplayPlayerController::HandlePlacePressed()
{
	// A Blueprint owns the placement graph by default; see bCppOwnsPlacement.
	if (!bCppOwnsPlacement)
	{
		return;
	}

	// Place a block from the currently selected quick slot at the targeted location.
	if (bInventoryOpen || bIsPaused)
	{
		return;
	}

	AWorldGenerator* WorldGen = nullptr;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AWorldGenerator> It(World); It; ++It)
		{
			WorldGen = *It;
			break;
		}
	}

	if (!WorldGen)
	{
		return;
	}

	// Trace for the placement location.
	FVector BreakPos, PlacePos;
	uint8 HitBlockID = 0;
	APlayerCameraManager* Cam = PlayerCameraManager;
	if (!WorldGen->TraceForBlock(Cam, 500.0f, BreakPos, PlacePos, HitBlockID))
	{
		return;
	}

	// Determine the block to place from the selected quick slot.
	uint8 BlockToPlace = 0;
	{
		UUserWidget* QuickSlotsHud = UQuickSlotsInventorySystem::ResolveQuickSlotsWidget(GetPawn());
		const int32 SelectedSlot = QuickSlotsHud
			? UQuickSlotsInventorySystem::GetSelectedQuickSlotIndex(QuickSlotsHud)
			: 0;
		const FQuickSlotData SlotData =
			UQuickSlotsInventorySystem::GetQuickSlotData(SelectedSlot);
		BlockToPlace = SlotData.BlockID;
	}

	if (BlockToPlace == 0)
	{
		// No block in selected slot.
		return;
	}

	// Place the block.
	FIntVector Voxel;
	WorldGen->WorldLocationToVoxelCoord(PlacePos, Voxel.X, Voxel.Y, Voxel.Z);
	EPlaceBlockResult Result = WorldGen->TryPlaceBlock(Voxel, BlockToPlace, 0, true, true, Cam->GetCameraLocation(), PlacePos);

	if (Result != EPlaceBlockResult::Success)
	{
		UE_LOG(LogTemp, Log, TEXT("PlaceBlock failed: %s"), FPlacementRules::ToString(Result));
	}
}

bool AGameplayPlayerController::TryMeleeAttack()
{
	if (bInventoryOpen || bIsPaused)
	{
		return false;
	}

	APawn* PlayerPawn = GetPawn();
	UPlayerVitalSystem* Vitals = PlayerPawn
		? PlayerPawn->FindComponentByClass<UPlayerVitalSystem>()
		: nullptr;
	return Vitals && Vitals->TryMeleeAttack();
}

void AGameplayPlayerController::SelectQuickSlotByIndex(const int32 SlotIndex)
{
	if (UQuickSlotsWidget* HUD = GetQuickSlotsWidget())
	{
		UQuickSlotsInventorySystem::SetSelectedQuickSlotIndex(HUD, SlotIndex);
	}
}

void AGameplayPlayerController::HandleSwitchItem(const FInputActionValue& Value)
{
	if (bInventoryOpen || bIsPaused)
	{
		return;
	}

	UQuickSlotsWidget* HUD = GetQuickSlotsWidget();
	if (!HUD)
	{
		return;
	}

	const float Axis = Value.Get<float>();
	if (FMath::Abs(Axis) < KINDA_SMALL_NUMBER)
	{
		return;
	}

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (LastSwitchItemTime >= 0.0f && Now - LastSwitchItemTime < 0.08f)
	{
		return;
	}
	LastSwitchItemTime = Now;

	const int32 Delta = Axis > 0.0f ? 1 : -1;
	const int32 Next = FMath::Clamp(
		HUD->SelectedID + Delta,
		0,
		UQuickSlotsInventorySystem::NUM_QUICK_SLOTS - 1);
	HUD->SelectedSlotID(Next);
}

bool AGameplayPlayerController::IsAnyPanelOpen() const
{
	return bInventoryOpen
		|| bIsPaused
		|| (FurnaceWidget && FurnaceWidget->IsVisible())
		|| (ContainerWidget && ContainerWidget->IsVisible())
		|| (CraftingWidget && CraftingWidget->IsVisible());
}

void AGameplayPlayerController::HandleQuickSlot1() { SelectQuickSlotByIndex(0); }
void AGameplayPlayerController::HandleQuickSlot2() { SelectQuickSlotByIndex(1); }
void AGameplayPlayerController::HandleQuickSlot3() { SelectQuickSlotByIndex(2); }
void AGameplayPlayerController::HandleQuickSlot4() { SelectQuickSlotByIndex(3); }
void AGameplayPlayerController::HandleQuickSlot5() { SelectQuickSlotByIndex(4); }
void AGameplayPlayerController::HandleQuickSlot6() { SelectQuickSlotByIndex(5); }
void AGameplayPlayerController::HandleQuickSlot7() { SelectQuickSlotByIndex(6); }
void AGameplayPlayerController::HandleQuickSlot8() { SelectQuickSlotByIndex(7); }
void AGameplayPlayerController::HandleQuickSlot9() { SelectQuickSlotByIndex(8); }
