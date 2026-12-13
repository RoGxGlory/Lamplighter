// LAMPLIGHTER - native quick-slot HUD contract (UI-01g).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "UI/QuickSlotsWidget.h"
#include "QuickSlotsInventorySystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FQuickSlotHudContractTest,
	"Lamplighter.UI.QuickSlotHudContract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FQuickSlotHudContractTest::RunTest(const FString& Parameters)
{
	UClass* WidgetClass = UQuickSlotsWidget::StaticClass();
	TestNotNull(TEXT("quick-slot widget class"), WidgetClass);

	// The inventory system drives the HUD through reflection; these three names are the bridge.
	TestNotNull(TEXT("SelectedSlotID event exists"),
		WidgetClass->FindFunctionByName(FName(TEXT("SelectedSlotID"))));
	TestNotNull(TEXT("SelectedID property exists"),
		WidgetClass->FindPropertyByName(FName(TEXT("SelectedID"))));
	TestNotNull(TEXT("ItemImages array exists"),
		WidgetClass->FindPropertyByName(FName(TEXT("ItemImages"))));

	const UQuickSlotsWidget* Defaults = GetDefault<UQuickSlotsWidget>();
	TestNotNull(TEXT("default object"), Defaults);
	if (Defaults)
	{
		TestEqual(TEXT("HUD never blocks gameplay clicks"),
			static_cast<int32>(Defaults->GetVisibility()),
			static_cast<int32>(ESlateVisibility::HitTestInvisible));
	}

	TestEqual(TEXT("nine quick slots"), UQuickSlotsInventorySystem::NUM_QUICK_SLOTS, 9);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
