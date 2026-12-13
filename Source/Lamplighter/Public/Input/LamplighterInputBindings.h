// LAMPLIGHTER - persistent, rebindable gameplay input.
//
// Two kinds of actions share one owner:
//  - Raw hotkeys (quick slots, inventory, close panel, drop) are read by the gameplay player
//    controller on every key event, independent of Enhanced Input mapping assets.
//  - Enhanced actions (jump, mine, place/interact) keep their Blueprint or C++ handlers and are
//    remapped at runtime in IMC_Default, then the Enhanced Input subsystem is rebuilt.
//
// Every change is written to GameUserSettings.ini immediately, so a rebind survives restart.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "InputCoreTypes.h"
#include "LamplighterInputBindings.generated.h"

class UInputMappingContext;

UENUM(BlueprintType)
enum class ELamplighterInputAction : uint8
{
	QuickSlot1 UMETA(DisplayName = "Quick Slot 1"),
	QuickSlot2 UMETA(DisplayName = "Quick Slot 2"),
	QuickSlot3 UMETA(DisplayName = "Quick Slot 3"),
	QuickSlot4 UMETA(DisplayName = "Quick Slot 4"),
	QuickSlot5 UMETA(DisplayName = "Quick Slot 5"),
	QuickSlot6 UMETA(DisplayName = "Quick Slot 6"),
	QuickSlot7 UMETA(DisplayName = "Quick Slot 7"),
	QuickSlot8 UMETA(DisplayName = "Quick Slot 8"),
	QuickSlot9 UMETA(DisplayName = "Quick Slot 9"),
	Inventory UMETA(DisplayName = "Inventory"),
	ClosePanel UMETA(DisplayName = "Close Panel"),
	DropItem UMETA(DisplayName = "Drop Item"),
	Jump UMETA(DisplayName = "Jump"),
	Mine UMETA(DisplayName = "Mine / Attack"),
	Place UMETA(DisplayName = "Place / Interact"),
	MoveForward UMETA(DisplayName = "Move Forward"),
	MoveBack UMETA(DisplayName = "Move Back"),
	MoveLeft UMETA(DisplayName = "Move Left"),
	MoveRight UMETA(DisplayName = "Move Right")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FOnLamplighterInputBindingChanged,
	ELamplighterInputAction, Action,
	FKey, NewKey);

UCLASS()
class LAMPLIGHTER_API UInputBindingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Current key for an action. Always valid (defaults are seeded at initialize). */
	UFUNCTION(BlueprintPure, Category = "Input|Bindings")
	FKey GetKey(ELamplighterInputAction Action) const;

	/**
	 * Rebind an action. A key already used by another action is swapped to the old key so
	 * two actions never share one input. Persists immediately; Enhanced actions are applied
	 * to IMC_Default and the control mappings are rebuilt.
	 */
	UFUNCTION(BlueprintCallable, Category = "Input|Bindings")
	bool SetKey(ELamplighterInputAction Action, FKey NewKey);

	UFUNCTION(BlueprintCallable, Category = "Input|Bindings")
	void ResetToDefaults();

	/** Human-readable label used by the settings controls page. */
	UFUNCTION(BlueprintPure, Category = "Input|Bindings")
	static FText GetActionLabel(ELamplighterInputAction Action);

	/** Short, chip-friendly label for a key ("1", "TAB", "E", "ESPACE", "CLIC G."). */
	UFUNCTION(BlueprintPure, Category = "Input|Bindings")
	static FText GetKeyLabel(const FKey& Key);

	/** Every rebindable action, in display order. */
	static TArray<ELamplighterInputAction> GetAllActions();

	/** True when the controller executes this action itself (no Enhanced Input asset). */
	static bool IsRawAction(ELamplighterInputAction Action);

	/** True when this action is applied to IMC_Default and consumed by Enhanced Input. */
	static bool IsEnhancedAction(ELamplighterInputAction Action);

	/** True for the four directions mapped to IA_Move. */
	static bool IsMovementAction(ELamplighterInputAction Action);

	/** Raw hotkeys are keyboard-only; jump/mine/place also accept mouse buttons. */
	static bool IsKeyAllowedForAction(ELamplighterInputAction Action, const FKey& Key);

	/** Factory defaults. */
	static FKey GetDefaultKey(ELamplighterInputAction Action);

	/**
	 * Apply the saved enhanced keys to a loaded gameplay mapping context and rebuild the
	 * Enhanced Input control mappings. Raw actions do not use the context.
	 */
	void ApplyToMappingContext(UInputMappingContext* Context);

	UPROPERTY(BlueprintAssignable, Category = "Input|Bindings")
	FOnLamplighterInputBindingChanged OnBindingChanged;

private:
	void LoadFromConfig();
	void SaveToConfig() const;
	static FString ActionConfigKey(ELamplighterInputAction Action);

	/** Load IMC_Default, rewrite the three enhanced actions and rebuild. */
	void ApplyEnhancedMappings();

	/** Write one Key into a context, preserving its gamepad mappings and triggers. */
	void WriteEnhancedKey(
		UInputMappingContext* Context,
		class UInputAction* Action,
		const FKey& Key,
		bool bAllowAdding);

	/** Rewrite the primary keyboard mapping for one movement direction in IA_Move. */
	void WriteMoveKey(
		UInputMappingContext* Context,
		class UInputAction* MoveAction,
		ELamplighterInputAction Action,
		const FKey& Key);

	TMap<ELamplighterInputAction, FKey> Keys;
};

namespace LamplighterInputBindings
{
	/** Resolve the game-instance binding subsystem from any world context object. */
	LAMPLIGHTER_API UInputBindingSubsystem* Get(const UObject* WorldContext);

	/** True when `Key` is currently bound to `Action`. */
	LAMPLIGHTER_API bool IsKeyBoundTo(
		const UObject* WorldContext,
		ELamplighterInputAction Action,
		const FKey& Key);
}
