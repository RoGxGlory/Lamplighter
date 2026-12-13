#include "Input/LamplighterInputBindings.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EnhancedInputLibrary.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Misc/ConfigCacheIni.h"

DEFINE_LOG_CATEGORY_STATIC(LogLamplighterInput, Log, All);

namespace
{
	const TCHAR* const InputConfigSection = TEXT("Lamplighter.Input");
	const TCHAR* const DefaultMappingContextPath = TEXT("/Game/Input/IMC_Default.IMC_Default");

	struct FEnhancedBindingTarget
	{
		const TCHAR* AssetPath = nullptr;

		/** True when the context does not map this action yet and a mapping may be added. */
		bool bAllowAdding = false;
	};

	enum class EMoveAxis : uint8
	{
		Forward,
		Back,
		Left,
		Right
	};

	EMoveAxis MoveAxisFor(const ELamplighterInputAction Action)
	{
		switch (Action)
		{
		case ELamplighterInputAction::MoveBack: return EMoveAxis::Back;
		case ELamplighterInputAction::MoveLeft: return EMoveAxis::Left;
		case ELamplighterInputAction::MoveRight: return EMoveAxis::Right;
		default: return EMoveAxis::Forward;
		}
	}

	/**
	 * The authored IA_Move mappings encode direction with modifiers: swizzle = forward/back,
	 * negate = back/left. The gamepad stick uses a dead-zone mapping and is ignored.
	 */
	bool MatchesMoveAxis(const FEnhancedActionKeyMapping& Mapping, const EMoveAxis Axis)
	{
		bool bSwizzle = false;
		bool bNegate = false;
		for (const TObjectPtr<UInputModifier>& Modifier : Mapping.Modifiers)
		{
			if (!Modifier)
			{
				continue;
			}
			bSwizzle |= Modifier->IsA<UInputModifierSwizzleAxis>();
			bNegate |= Modifier->IsA<UInputModifierNegate>();
		}

		switch (Axis)
		{
		case EMoveAxis::Forward: return bSwizzle && !bNegate;
		case EMoveAxis::Back: return bSwizzle && bNegate;
		case EMoveAxis::Left: return !bSwizzle && bNegate;
		case EMoveAxis::Right: return !bSwizzle && !bNegate;
		default: return false;
		}
	}

	void GetEnhancedBindingTargets(
		const ELamplighterInputAction Action,
		TArray<FEnhancedBindingTarget>& OutTargets)
	{
		switch (Action)
		{
		case ELamplighterInputAction::Jump:
			OutTargets.Add({ TEXT("/Game/Input/Actions/IA_Jump.IA_Jump"), false });
			break;
		case ELamplighterInputAction::Mine:
			OutTargets.Add({ TEXT("/Game/Input/Actions/IA_Break.IA_Break"), false });
			break;
		case ELamplighterInputAction::Place:
			// IA_Interact owns the Blueprint interaction; IA_PlaceBlock owns the C++ placement
			// pipeline and is intentionally absent from the authored context, so it is added.
			OutTargets.Add({ TEXT("/Game/Input/Actions/IA_Interact.IA_Interact"), false });
			OutTargets.Add({ TEXT("/Game/Input/Actions/IA_PlaceBlock.IA_PlaceBlock"), true });
			break;
		default:
			break;
		}
	}
}

TArray<ELamplighterInputAction> UInputBindingSubsystem::GetAllActions()
{
	return {
		ELamplighterInputAction::MoveForward,
		ELamplighterInputAction::MoveBack,
		ELamplighterInputAction::MoveLeft,
		ELamplighterInputAction::MoveRight,
		ELamplighterInputAction::Jump,
		ELamplighterInputAction::Mine,
		ELamplighterInputAction::Place,
		ELamplighterInputAction::QuickSlot1,
		ELamplighterInputAction::QuickSlot2,
		ELamplighterInputAction::QuickSlot3,
		ELamplighterInputAction::QuickSlot4,
		ELamplighterInputAction::QuickSlot5,
		ELamplighterInputAction::QuickSlot6,
		ELamplighterInputAction::QuickSlot7,
		ELamplighterInputAction::QuickSlot8,
		ELamplighterInputAction::QuickSlot9,
		ELamplighterInputAction::Inventory,
		ELamplighterInputAction::ClosePanel,
		ELamplighterInputAction::DropItem
	};
}

bool UInputBindingSubsystem::IsRawAction(const ELamplighterInputAction Action)
{
	switch (Action)
	{
	case ELamplighterInputAction::Jump:
	case ELamplighterInputAction::Mine:
	case ELamplighterInputAction::Place:
	case ELamplighterInputAction::MoveForward:
	case ELamplighterInputAction::MoveBack:
	case ELamplighterInputAction::MoveLeft:
	case ELamplighterInputAction::MoveRight:
		return false;
	default:
		return true;
	}
}

bool UInputBindingSubsystem::IsEnhancedAction(const ELamplighterInputAction Action)
{
	return !IsRawAction(Action);
}

bool UInputBindingSubsystem::IsMovementAction(const ELamplighterInputAction Action)
{
	switch (Action)
	{
	case ELamplighterInputAction::MoveForward:
	case ELamplighterInputAction::MoveBack:
	case ELamplighterInputAction::MoveLeft:
	case ELamplighterInputAction::MoveRight:
		return true;
	default:
		return false;
	}
}

bool UInputBindingSubsystem::IsKeyAllowedForAction(
	const ELamplighterInputAction Action,
	const FKey& Key)
{
	if (!Key.IsValid() || Key.IsModifierKey())
	{
		return false;
	}

	// Raw hotkeys are keyboard-only so a mouse binding can never make mining or placing
	// unplayable. Jump/mine/place keep their authored mouse defaults and accept mouse keys.
	return !IsRawAction(Action) || !Key.IsMouseButton();
}

FKey UInputBindingSubsystem::GetDefaultKey(const ELamplighterInputAction Action)
{
	switch (Action)
	{
	case ELamplighterInputAction::QuickSlot1: return EKeys::One;
	case ELamplighterInputAction::QuickSlot2: return EKeys::Two;
	case ELamplighterInputAction::QuickSlot3: return EKeys::Three;
	case ELamplighterInputAction::QuickSlot4: return EKeys::Four;
	case ELamplighterInputAction::QuickSlot5: return EKeys::Five;
	case ELamplighterInputAction::QuickSlot6: return EKeys::Six;
	case ELamplighterInputAction::QuickSlot7: return EKeys::Seven;
	case ELamplighterInputAction::QuickSlot8: return EKeys::Eight;
	case ELamplighterInputAction::QuickSlot9: return EKeys::Nine;
	case ELamplighterInputAction::Inventory: return EKeys::E;
	case ELamplighterInputAction::ClosePanel: return EKeys::Tab;
	case ELamplighterInputAction::DropItem: return EKeys::A;
	case ELamplighterInputAction::Jump: return EKeys::SpaceBar;
	case ELamplighterInputAction::Mine: return EKeys::LeftMouseButton;
	case ELamplighterInputAction::Place: return EKeys::RightMouseButton;
	case ELamplighterInputAction::MoveForward: return EKeys::Z;
	case ELamplighterInputAction::MoveBack: return EKeys::S;
	case ELamplighterInputAction::MoveLeft: return EKeys::Q;
	case ELamplighterInputAction::MoveRight: return EKeys::D;
	default: return EKeys::Invalid;
	}
}

FText UInputBindingSubsystem::GetActionLabel(const ELamplighterInputAction Action)
{
	switch (Action)
	{
	case ELamplighterInputAction::QuickSlot1: return NSLOCTEXT("LamplighterInput", "QuickSlot1", "EMPLACEMENT 1");
	case ELamplighterInputAction::QuickSlot2: return NSLOCTEXT("LamplighterInput", "QuickSlot2", "EMPLACEMENT 2");
	case ELamplighterInputAction::QuickSlot3: return NSLOCTEXT("LamplighterInput", "QuickSlot3", "EMPLACEMENT 3");
	case ELamplighterInputAction::QuickSlot4: return NSLOCTEXT("LamplighterInput", "QuickSlot4", "EMPLACEMENT 4");
	case ELamplighterInputAction::QuickSlot5: return NSLOCTEXT("LamplighterInput", "QuickSlot5", "EMPLACEMENT 5");
	case ELamplighterInputAction::QuickSlot6: return NSLOCTEXT("LamplighterInput", "QuickSlot6", "EMPLACEMENT 6");
	case ELamplighterInputAction::QuickSlot7: return NSLOCTEXT("LamplighterInput", "QuickSlot7", "EMPLACEMENT 7");
	case ELamplighterInputAction::QuickSlot8: return NSLOCTEXT("LamplighterInput", "QuickSlot8", "EMPLACEMENT 8");
	case ELamplighterInputAction::QuickSlot9: return NSLOCTEXT("LamplighterInput", "QuickSlot9", "EMPLACEMENT 9");
	case ELamplighterInputAction::Inventory: return NSLOCTEXT("LamplighterInput", "Inventory", "INVENTAIRE");
	case ELamplighterInputAction::ClosePanel: return NSLOCTEXT("LamplighterInput", "ClosePanel", "FERMER");
	case ELamplighterInputAction::DropItem: return NSLOCTEXT("LamplighterInput", "DropItem", "JETER OBJET");
	case ELamplighterInputAction::Jump: return NSLOCTEXT("LamplighterInput", "Jump", "SAUT");
	case ELamplighterInputAction::Mine: return NSLOCTEXT("LamplighterInput", "Mine", "MINER");
	case ELamplighterInputAction::Place: return NSLOCTEXT("LamplighterInput", "Place", "PLACER");
	case ELamplighterInputAction::MoveForward: return NSLOCTEXT("LamplighterInput", "MoveForward", "AVANCER");
	case ELamplighterInputAction::MoveBack: return NSLOCTEXT("LamplighterInput", "MoveBack", "RECULER");
	case ELamplighterInputAction::MoveLeft: return NSLOCTEXT("LamplighterInput", "MoveLeft", "GAUCHE");
	case ELamplighterInputAction::MoveRight: return NSLOCTEXT("LamplighterInput", "MoveRight", "DROITE");
	default: return FText::GetEmpty();
	}
}

FText UInputBindingSubsystem::GetKeyLabel(const FKey& Key)
{
	if (!Key.IsValid())
	{
		return NSLOCTEXT("LamplighterInput", "KeyUnbound", "—");
	}

	const FName Name = Key.GetFName();
	if (Name == TEXT("One")) { return NSLOCTEXT("LamplighterInput", "KeyOne", "1"); }
	if (Name == TEXT("Two")) { return NSLOCTEXT("LamplighterInput", "KeyTwo", "2"); }
	if (Name == TEXT("Three")) { return NSLOCTEXT("LamplighterInput", "KeyThree", "3"); }
	if (Name == TEXT("Four")) { return NSLOCTEXT("LamplighterInput", "KeyFour", "4"); }
	if (Name == TEXT("Five")) { return NSLOCTEXT("LamplighterInput", "KeyFive", "5"); }
	if (Name == TEXT("Six")) { return NSLOCTEXT("LamplighterInput", "KeySix", "6"); }
	if (Name == TEXT("Seven")) { return NSLOCTEXT("LamplighterInput", "KeySeven", "7"); }
	if (Name == TEXT("Eight")) { return NSLOCTEXT("LamplighterInput", "KeyEight", "8"); }
	if (Name == TEXT("Nine")) { return NSLOCTEXT("LamplighterInput", "KeyNine", "9"); }
	if (Name == TEXT("Zero")) { return NSLOCTEXT("LamplighterInput", "KeyZero", "0"); }
	if (Name == TEXT("Tab")) { return NSLOCTEXT("LamplighterInput", "KeyTab", "TAB"); }
	if (Name == TEXT("SpaceBar")) { return NSLOCTEXT("LamplighterInput", "KeySpace", "ESPACE"); }
	if (Name == TEXT("Escape")) { return NSLOCTEXT("LamplighterInput", "KeyEscape", "ÉCHAP"); }
	if (Name == TEXT("Enter")) { return NSLOCTEXT("LamplighterInput", "KeyEnter", "ENTRÉE"); }
	if (Name == TEXT("LeftShift")) { return NSLOCTEXT("LamplighterInput", "KeyLeftShift", "MAJ G."); }
	if (Name == TEXT("RightShift")) { return NSLOCTEXT("LamplighterInput", "KeyRightShift", "MAJ D."); }
	if (Name == TEXT("LeftControl")) { return NSLOCTEXT("LamplighterInput", "KeyLeftCtrl", "CTRL G."); }
	if (Name == TEXT("RightControl")) { return NSLOCTEXT("LamplighterInput", "KeyRightCtrl", "CTRL D."); }
	if (Name == TEXT("LeftAlt")) { return NSLOCTEXT("LamplighterInput", "KeyLeftAlt", "ALT G."); }
	if (Name == TEXT("RightAlt")) { return NSLOCTEXT("LamplighterInput", "KeyRightAlt", "ALT D."); }
	if (Name == TEXT("LeftMouseButton")) { return NSLOCTEXT("LamplighterInput", "KeyLMB", "CLIC G."); }
	if (Name == TEXT("RightMouseButton")) { return NSLOCTEXT("LamplighterInput", "KeyRMB", "CLIC D."); }
	if (Name == TEXT("MiddleMouseButton")) { return NSLOCTEXT("LamplighterInput", "KeyMMB", "CLIC M."); }

	return FText::FromString(Key.ToString().ToUpper());
}

void UInputBindingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadFromConfig();
}

void UInputBindingSubsystem::LoadFromConfig()
{
	Keys.Reset();
	for (const ELamplighterInputAction Action : GetAllActions())
	{
		FKey Key = GetDefaultKey(Action);
		FString Stored;
		if (GConfig && GConfig->GetString(InputConfigSection, *ActionConfigKey(Action), Stored, GGameUserSettingsIni))
		{
			const FKey Parsed(*Stored);
			if (IsKeyAllowedForAction(Action, Parsed))
			{
				Key = Parsed;
			}
		}
		Keys.Add(Action, Key);
	}
}

void UInputBindingSubsystem::SaveToConfig() const
{
	if (!GConfig)
	{
		return;
	}

	for (const TPair<ELamplighterInputAction, FKey>& Pair : Keys)
	{
		if (Pair.Value.IsValid())
		{
			GConfig->SetString(
				InputConfigSection,
				*ActionConfigKey(Pair.Key),
				*Pair.Value.ToString(),
				GGameUserSettingsIni);
		}
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}

FString UInputBindingSubsystem::ActionConfigKey(const ELamplighterInputAction Action)
{
	const UEnum* Enum = StaticEnum<ELamplighterInputAction>();
	return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Action)) : FString::FromInt(static_cast<int32>(Action));
}

FKey UInputBindingSubsystem::GetKey(const ELamplighterInputAction Action) const
{
	if (const FKey* Found = Keys.Find(Action))
	{
		return *Found;
	}
	return GetDefaultKey(Action);
}

bool UInputBindingSubsystem::SetKey(const ELamplighterInputAction Action, const FKey NewKey)
{
	if (!IsKeyAllowedForAction(Action, NewKey))
	{
		return false;
	}

	const FKey OldKey = GetKey(Action);
	if (OldKey == NewKey)
	{
		return true;
	}

	// Swap with the action that already owns this key instead of creating a conflict.
	// Raw hotkeys cannot receive a mouse button, so such a swap is refused entirely.
	ELamplighterInputAction SwappedAction = ELamplighterInputAction::Jump;
	bool bHasSwap = false;
	for (const ELamplighterInputAction Other : GetAllActions())
	{
		if (Other != Action && GetKey(Other) == NewKey)
		{
			if (!IsKeyAllowedForAction(Other, OldKey))
			{
				UE_LOG(LogLamplighterInput, Warning,
					TEXT("Cannot bind %s to %s: %s would receive an invalid key."),
					*ActionConfigKey(Action), *NewKey.ToString(), *ActionConfigKey(Other));
				return false;
			}
			SwappedAction = Other;
			bHasSwap = true;
			break;
		}
	}

	if (bHasSwap)
	{
		Keys.Add(SwappedAction, OldKey);
		OnBindingChanged.Broadcast(SwappedAction, OldKey);
	}

	Keys.Add(Action, NewKey);
	if (IsEnhancedAction(Action) || (bHasSwap && IsEnhancedAction(SwappedAction)))
	{
		ApplyEnhancedMappings();
	}
	SaveToConfig();
	OnBindingChanged.Broadcast(Action, NewKey);
	UE_LOG(LogLamplighterInput, Log, TEXT("Rebound %s to %s."),
		*ActionConfigKey(Action), *NewKey.ToString());
	return true;
}

void UInputBindingSubsystem::ResetToDefaults()
{
	for (const ELamplighterInputAction Action : GetAllActions())
	{
		const FKey Default = GetDefaultKey(Action);
		Keys.Add(Action, Default);
		OnBindingChanged.Broadcast(Action, Default);
	}
	ApplyEnhancedMappings();
	SaveToConfig();
}

void UInputBindingSubsystem::WriteEnhancedKey(
	UInputMappingContext* Context,
	UInputAction* Action,
	const FKey& Key,
	const bool bAllowAdding)
{
	if (!Context || !Action)
	{
		return;
	}

	// Prefer rewriting the existing keyboard/mouse mapping in place: this keeps the authored
	// triggers, modifiers and player-mappable settings, and leaves the gamepad mapping intact.
	const TArray<FEnhancedActionKeyMapping>& Mappings = Context->GetMappings();
	int32 WritableIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Mappings.Num(); ++Index)
	{
		const FEnhancedActionKeyMapping& Mapping = Mappings[Index];
		if (Mapping.Action != Action || Mapping.Key.IsGamepadKey())
		{
			continue;
		}
		if (WritableIndex == INDEX_NONE)
		{
			WritableIndex = Index;
		}
	}

	if (WritableIndex != INDEX_NONE)
	{
		Context->GetMapping(WritableIndex).Key = Key;
		return;
	}

	if (bAllowAdding)
	{
		Context->MapKey(Action, Key);
	}
}

void UInputBindingSubsystem::WriteMoveKey(
	UInputMappingContext* Context,
	UInputAction* MoveAction,
	const ELamplighterInputAction Action,
	const FKey& Key)
{
	if (!Context || !MoveAction)
	{
		return;
	}

	// The first matching keyboard mapping is the ZQSD/WASD primary; later ones are the arrow
	// alternates and must keep their authored keys.
	const TArray<FEnhancedActionKeyMapping>& Mappings = Context->GetMappings();
	for (int32 Index = 0; Index < Mappings.Num(); ++Index)
	{
		const FEnhancedActionKeyMapping& Mapping = Mappings[Index];
		if (Mapping.Action != MoveAction || Mapping.Key.IsGamepadKey() || Mapping.Key.IsAnalog())
		{
			continue;
		}
		if (!MatchesMoveAxis(Mapping, MoveAxisFor(Action)))
		{
			continue;
		}

		Context->GetMapping(Index).Key = Key;
		return;
	}

	UE_LOG(LogLamplighterInput, Warning,
		TEXT("No IA_Move keyboard mapping found for %s."), *ActionConfigKey(Action));
}

void UInputBindingSubsystem::ApplyToMappingContext(UInputMappingContext* Context)
{
	if (!Context)
	{
		return;
	}

	UInputAction* MoveAction = LoadObject<UInputAction>(
		nullptr, TEXT("/Game/Input/Actions/IA_Move.IA_Move"));

	for (const ELamplighterInputAction Action : GetAllActions())
	{
		if (!IsEnhancedAction(Action))
		{
			continue;
		}

		if (IsMovementAction(Action))
		{
			WriteMoveKey(Context, MoveAction, Action, GetKey(Action));
			continue;
		}

		TArray<FEnhancedBindingTarget> Targets;
		GetEnhancedBindingTargets(Action, Targets);
		for (const FEnhancedBindingTarget& Target : Targets)
		{
			UInputAction* InputAction = LoadObject<UInputAction>(nullptr, Target.AssetPath);
			WriteEnhancedKey(Context, InputAction, GetKey(Action), Target.bAllowAdding);
		}
	}

	// Rebuild so the live input stack uses the new keys immediately.
	UEnhancedInputLibrary::RequestRebuildControlMappingsUsingContext(Context, true);
}

void UInputBindingSubsystem::ApplyEnhancedMappings()
{
	if (UInputMappingContext* Context =
		LoadObject<UInputMappingContext>(nullptr, DefaultMappingContextPath))
	{
		ApplyToMappingContext(Context);
	}
}

UInputBindingSubsystem* LamplighterInputBindings::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}

	if (const UWorld* World = WorldContext->GetWorld())
	{
		if (UGameInstance* GameInstance = World->GetGameInstance())
		{
			return GameInstance->GetSubsystem<UInputBindingSubsystem>();
		}
	}
	return nullptr;
}

bool LamplighterInputBindings::IsKeyBoundTo(
	const UObject* WorldContext,
	const ELamplighterInputAction Action,
	const FKey& Key)
{
	const UInputBindingSubsystem* Bindings = Get(WorldContext);
	return Bindings && Bindings->GetKey(Action) == Key;
}
