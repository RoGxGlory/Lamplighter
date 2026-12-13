#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Input/LamplighterInputBindings.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FInputBindingDefaultsTest,
	"Lamplighter.Input.BindingDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInputBindingDefaultsTest::RunTest(const FString& Parameters)
{
	const TArray<ELamplighterInputAction> Actions = UInputBindingSubsystem::GetAllActions();
	TestEqual(TEXT("nineteen inputs are rebindable"), Actions.Num(), 19);

	TestTrue(TEXT("slot 1 defaults to 1"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::QuickSlot1) == EKeys::One);
	TestTrue(TEXT("slot 5 defaults to 5"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::QuickSlot5) == EKeys::Five);
	TestTrue(TEXT("slot 9 defaults to 9"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::QuickSlot9) == EKeys::Nine);
	TestTrue(TEXT("inventory defaults to E"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::Inventory) == EKeys::E);
	TestTrue(TEXT("close panel defaults to Tab"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::ClosePanel) == EKeys::Tab);
	TestTrue(TEXT("drop item defaults to A"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::DropItem) == EKeys::A);
	TestTrue(TEXT("jump defaults to Space"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::Jump) == EKeys::SpaceBar);
	TestTrue(TEXT("mine defaults to left mouse"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::Mine) == EKeys::LeftMouseButton);
	TestTrue(TEXT("place defaults to right mouse"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::Place) == EKeys::RightMouseButton);
	TestTrue(TEXT("move forward defaults to Z"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::MoveForward) == EKeys::Z);
	TestTrue(TEXT("move back defaults to S"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::MoveBack) == EKeys::S);
	TestTrue(TEXT("move left defaults to Q"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::MoveLeft) == EKeys::Q);
	TestTrue(TEXT("move right defaults to D"),
		UInputBindingSubsystem::GetDefaultKey(ELamplighterInputAction::MoveRight) == EKeys::D);

	TestTrue(TEXT("move forward is an enhanced movement action"),
		UInputBindingSubsystem::IsEnhancedAction(ELamplighterInputAction::MoveForward)
		&& UInputBindingSubsystem::IsMovementAction(ELamplighterInputAction::MoveForward));

	TestTrue(TEXT("jump is an enhanced action"),
		UInputBindingSubsystem::IsEnhancedAction(ELamplighterInputAction::Jump));
	TestTrue(TEXT("mine is an enhanced action"),
		UInputBindingSubsystem::IsEnhancedAction(ELamplighterInputAction::Mine));
	TestTrue(TEXT("place is an enhanced action"),
		UInputBindingSubsystem::IsEnhancedAction(ELamplighterInputAction::Place));
	TestTrue(TEXT("inventory stays a raw action"),
		UInputBindingSubsystem::IsRawAction(ELamplighterInputAction::Inventory));

	TestTrue(TEXT("raw hotkeys reject mouse buttons"),
		!UInputBindingSubsystem::IsKeyAllowedForAction(
			ELamplighterInputAction::Inventory, EKeys::LeftMouseButton));
	TestTrue(TEXT("mine accepts mouse buttons"),
		UInputBindingSubsystem::IsKeyAllowedForAction(
			ELamplighterInputAction::Mine, EKeys::LeftMouseButton));
	TestTrue(TEXT("jump accepts a keyboard key"),
		UInputBindingSubsystem::IsKeyAllowedForAction(
			ELamplighterInputAction::Jump, EKeys::J));

	TestEqual(TEXT("key label for 1"),
		UInputBindingSubsystem::GetKeyLabel(EKeys::One).ToString(), FString(TEXT("1")));
	TestEqual(TEXT("key label for Tab"),
		UInputBindingSubsystem::GetKeyLabel(EKeys::Tab).ToString(), FString(TEXT("TAB")));
	TestEqual(TEXT("key label for E"),
		UInputBindingSubsystem::GetKeyLabel(EKeys::E).ToString(), FString(TEXT("E")));
	TestEqual(TEXT("key label for Space"),
		UInputBindingSubsystem::GetKeyLabel(EKeys::SpaceBar).ToString(), FString(TEXT("ESPACE")));
	TestEqual(TEXT("key label for left mouse"),
		UInputBindingSubsystem::GetKeyLabel(EKeys::LeftMouseButton).ToString(), FString(TEXT("CLIC G.")));

	TestEqual(TEXT("slot 1 label"),
		UInputBindingSubsystem::GetActionLabel(ELamplighterInputAction::QuickSlot1).ToString(),
		FString(TEXT("EMPLACEMENT 1")));
	TestEqual(TEXT("inventory label"),
		UInputBindingSubsystem::GetActionLabel(ELamplighterInputAction::Inventory).ToString(),
		FString(TEXT("INVENTAIRE")));

	return true;
}

#endif
