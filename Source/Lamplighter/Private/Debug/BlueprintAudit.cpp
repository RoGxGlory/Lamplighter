// LAMPLIGHTER - editor-only Blueprint graph audit for the legacy HUD port.
//
// `mdw.Debug.DumpBlueprintGraphs` prints the event/function graphs and HUD-related CDO
// properties of the Blueprints that still mention WB_HUD / WB_QuickSlots. It is a development
// tool only; everything is compiled out in non-editor targets.

#include "CoreMinimal.h"

#if WITH_EDITOR

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SimpleConstructionScript.h"
#include "HAL/IConsoleManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_EnhancedInputAction.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_InputKey.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "InputAction.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	const TCHAR* const AuditedBlueprints[] = {
		TEXT("/Game/General_Blueprints/Minecraft_Systems/AC_Inventory.AC_Inventory"),
		TEXT("/Game/General_Blueprints/Minecraft_Systems/AC_DestroySystem.AC_DestroySystem"),
		TEXT("/Game/General_Blueprints/Minecraft_Systems/AC_BlockPlacement.AC_BlockPlacement"),
		TEXT("/Game/General_Blueprints/UI/WB_HUD.WB_HUD"),
		TEXT("/Game/General_Blueprints/UI/WB_QuickSlots.WB_QuickSlots"),
		TEXT("/Game/Variant_Horror/Blueprints/BP_HorrorCharacter.BP_HorrorCharacter"),
		TEXT("/Game/Interfaces/BPI_Inventory.BPI_Inventory"),
	};

	bool IsHudProperty(const FProperty* Property)
	{
		const FString Name = Property->GetName();
		return Name.Contains(TEXT("HUD"))
			|| Name.Contains(TEXT("Inventory"))
			|| Name.Contains(TEXT("Widget"))
			|| Name.Contains(TEXT("Quick"))
			|| Name.Contains(TEXT("Slot"))
			|| Name.Contains(TEXT("Show"));
	}

	void DumpProperties(const UObject* Object)
	{
		UE_LOG(LogTemp, Display, TEXT("  PROPERTIES %s"), *Object->GetClass()->GetName());
		for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
		{
			FProperty* Property = *It;
			if (!IsHudProperty(Property))
			{
				continue;
			}

			FString Value;
			Property->ExportTextItem_Direct(
				Value,
				Property->ContainerPtrToValuePtr<void>(Object),
				nullptr,
				const_cast<UObject*>(Object),
				PPF_None);
			UE_LOG(LogTemp, Display, TEXT("    %s = %s"), *Property->GetName(), *Value);
		}
	}

	void DumpGraphs(UBlueprint* Blueprint)
	{
		auto DumpGraphList = [Blueprint](const TCHAR* Label, const TArray<TObjectPtr<UEdGraph>>& Graphs)
		{
			for (const TObjectPtr<UEdGraph>& Graph : Graphs)
			{
				if (!Graph)
				{
					continue;
				}
				UE_LOG(LogTemp, Display, TEXT("  GRAPH %s :: %s"), Label, *Graph->GetName());
				for (UEdGraphNode* Node : Graph->Nodes)
				{
					if (!Node)
					{
						continue;
					}
					UE_LOG(LogTemp, Display, TEXT("    NODE %s :: %s"),
						*Node->GetClass()->GetName(),
						*Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString());

					if (const UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node))
					{
						UE_LOG(LogTemp, Display, TEXT("      CALL %s"),
							*Call->FunctionReference.GetMemberName().ToString());
					}
					if (const UK2Node_Event* Event = Cast<UK2Node_Event>(Node))
					{
						UE_LOG(LogTemp, Display, TEXT("      EVENT %s"),
							*Event->EventReference.GetMemberName().ToString());
					}
					if (const UK2Node_InputKey* Input = Cast<UK2Node_InputKey>(Node))
					{
						UE_LOG(LogTemp, Display, TEXT("      INPUTKEY %s consume=%d"),
							*Input->InputKey.ToString(), Input->bConsumeInput ? 1 : 0);
					}
					if (const UK2Node_EnhancedInputAction* Enhanced = Cast<UK2Node_EnhancedInputAction>(Node))
					{
						const FString ActionName = Enhanced->InputAction
							? Enhanced->InputAction->GetName()
							: FString(TEXT("None"));
						for (const UEdGraphPin* Pin : Enhanced->Pins)
						{
							if (!Pin || Pin->Direction != EGPD_Output
								|| Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec)
							{
								continue;
							}
							FString Linked;
							for (const UEdGraphPin* Target : Pin->LinkedTo)
							{
								if (Target && Target->GetOwningNode())
								{
									Linked += Target->GetOwningNode()
										->GetNodeTitle(ENodeTitleType::FullTitle).ToString();
									Linked += TEXT(" | ");
								}
							}
							UE_LOG(LogTemp, Display, TEXT("      EIA %s pin=%s linked=%s"),
								*ActionName, *Pin->PinName.ToString(),
								Linked.IsEmpty() ? TEXT("none") : *Linked);
						}
					}

					auto IsLegacyType = [](const FEdGraphPinType& Type)
					{
						const UObject* Sub = Type.PinSubCategoryObject.Get();
						const FString Name = Sub ? Sub->GetName() : FString();
						return Name.Contains(TEXT("WB_HUD"))
							|| Name.Contains(TEXT("WB_QuickSlots"));
					};
					for (const UEdGraphPin* Pin : Node->GetAllPins())
					{
						if (Pin && IsLegacyType(Pin->PinType))
						{
							const UObject* Sub = Pin->PinType.PinSubCategoryObject.Get();
							UE_LOG(LogTemp, Display,
								TEXT("      LEGACYPIN node=%s pin=%s type=%s"),
								*Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString(),
								*Pin->PinName.ToString(),
								Sub ? *Sub->GetName() : TEXT("?"));
						}
					}
					if (const UK2Node_FunctionEntry* Entry = Cast<UK2Node_FunctionEntry>(Node))
					{
						for (const FBPVariableDescription& Var : Entry->LocalVariables)
						{
							if (IsLegacyType(Var.VarType))
							{
								UE_LOG(LogTemp, Display,
									TEXT("      LOCALVAR %s type=%s"),
									*Var.VarName.ToString(),
									*Var.VarType.PinCategory.ToString());
							}
						}
					}
				}
			}
		};

		DumpGraphList(TEXT("Uber"), Blueprint->UbergraphPages);
		DumpGraphList(TEXT("Function"), Blueprint->FunctionGraphs);
		DumpGraphList(TEXT("Macro"), Blueprint->MacroGraphs);
	}

	void DumpBlueprint(const TCHAR* Path)
	{
		UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, Path);
		UE_LOG(LogTemp, Display, TEXT("=== BLUEPRINT %s -> %s"), Path, Blueprint ? TEXT("loaded") : TEXT("null"));
		if (!Blueprint)
		{
			return;
		}

		if (UClass* GeneratedClass = Blueprint->GeneratedClass)
		{
			if (UObject* CDO = GeneratedClass->GetDefaultObject())
			{
				DumpProperties(CDO);
			}
		}
		DumpGraphs(Blueprint);
	}

	void DumpBlueprintGraphs()
	{
		for (const TCHAR* Path : AuditedBlueprints)
		{
			DumpBlueprint(Path);
		}
	}

	FAutoConsoleCommand GDumpBlueprintGraphs(
		TEXT("mdw.Debug.DumpBlueprintGraphs"),
		TEXT("Dump the HUD-related Blueprint graphs and properties for the legacy HUD port."),
		FConsoleCommandDelegate::CreateStatic(&DumpBlueprintGraphs));
}

#endif // WITH_EDITOR
