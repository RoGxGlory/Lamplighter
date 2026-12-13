// LAMPLIGHTER - one-shot editor port of the legacy Blueprint HUD.
//
// `mdw.Debug.PortLegacyHud dry` lists the nodes/variables/functions that still reference
// WB_HUD or WB_QuickSlots. `mdw.Debug.PortLegacyHud apply` removes them in passes (nodes,
// then variables, then function graphs), recompiles/saves the Blueprints, verifies the
// asset-registry referencers and only then deletes both legacy widgets.
// Backup the .uasset files before running apply; the command refuses to delete an asset while
// a referencer remains.

#include "CoreMinimal.h"

#if WITH_EDITOR

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetData.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "HAL/IConsoleManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "ObjectTools.h"
#include "PackageTools.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	const TCHAR* const PortBlueprints[] = {
		TEXT("/Game/General_Blueprints/Minecraft_Systems/AC_Inventory.AC_Inventory"),
		TEXT("/Game/General_Blueprints/Minecraft_Systems/AC_DestroySystem.AC_DestroySystem"),
		TEXT("/Game/General_Blueprints/Minecraft_Systems/AC_BlockPlacement.AC_BlockPlacement"),
		TEXT("/Game/Variant_Horror/Blueprints/BP_HorrorCharacter.BP_HorrorCharacter"),
		TEXT("/Game/Interfaces/BPI_Inventory.BPI_Inventory"),
	};

	const TCHAR* const LegacyHudPackage = TEXT("/Game/General_Blueprints/UI/WB_HUD");
	const TCHAR* const LegacyQuickSlotsPackage = TEXT("/Game/General_Blueprints/UI/WB_QuickSlots");

	struct FPortEntry
	{
		UBlueprint* Blueprint = nullptr;
		TArray<UEdGraphNode*> NodesToRemove;
	};

	bool GCompileFailed = false;

	bool IsLegacyHudVariableName(const FName& Name)
	{
		return Name == TEXT("HUD")
			|| Name == TEXT("WB_QuickSlots")
			|| Name == TEXT("WB_BlockInfo")
			|| Name == TEXT("CachedQuickSlots");
	}

	bool IsLegacyHudVariableNode(const UEdGraphNode* Node)
	{
		if (const UK2Node_VariableGet* Get = Cast<UK2Node_VariableGet>(Node))
		{
			return IsLegacyHudVariableName(Get->VariableReference.GetMemberName());
		}
		if (const UK2Node_VariableSet* Set = Cast<UK2Node_VariableSet>(Node))
		{
			return IsLegacyHudVariableName(Set->VariableReference.GetMemberName());
		}
		return false;
	}

	bool IsLegacyHudNode(const UEdGraphNode* Node)
	{
		if (!Node)
		{
			return false;
		}

		if (IsLegacyHudVariableNode(Node))
		{
			return true;
		}

		const FString ClassName = Node->GetClass()->GetName();
		const FString Title = Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString();

		if (ClassName.Contains(TEXT("K2Node_CreateWidget"))
			|| ClassName.Contains(TEXT("K2Node_EnhancedInputAction")))
		{
			return Title.Contains(TEXT("WB HUD"))
				|| Title.Contains(TEXT("WB_QuickSlots"))
				|| Title.Contains(TEXT("IA_SwitchItem"));
		}

		if (const UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node))
		{
			const FName Function = Call->FunctionReference.GetMemberName();
			if (Function == TEXT("GetAllWidgetsOfClass")
				|| Function == TEXT("HideInfo")
				|| Function == TEXT("SwitchSlot")
				|| Function == TEXT("SetupImages")
				|| Function == TEXT("SetupHighlighting")
				|| Function == TEXT("HideAndClearImageSlot"))
			{
				return true;
			}
		}

		if (const UK2Node_Event* Event = Cast<UK2Node_Event>(Node))
		{
			if (Event->EventReference.GetMemberName() == TEXT("GetHUDRef"))
			{
				return true;
			}
		}

		// Any node that consumes a legacy HUD variable: SetVisibility on WB_BlockInfo,
		// Set HUD, SwitchSlot on WB_QuickSlots, etc.
		for (const UEdGraphPin* Pin : Node->GetAllPins())
		{
			for (const UEdGraphPin* Linked : Pin->LinkedTo)
			{
				if (Linked && IsLegacyHudVariableNode(Linked->GetOwningNode()))
				{
					return true;
				}
			}
		}

		return false;
	}

	void CollectNodes(FPortEntry& Entry)
	{
		auto ScanGraph = [&Entry](const TObjectPtr<UEdGraph>& GraphPtr)
		{
			UEdGraph* Graph = GraphPtr.Get();
			if (!Graph)
			{
				return;
			}
			for (UEdGraphNode* Node : Graph->Nodes)
			{
				if (IsLegacyHudNode(Node))
				{
					Entry.NodesToRemove.Add(Node);
					UE_LOG(LogTemp, Display, TEXT("  NODE %s :: %s :: %s"),
						*Graph->GetName(),
						*Node->GetClass()->GetName(),
						*Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString());
				}
			}
		};

		for (const TObjectPtr<UEdGraph>& Graph : Entry.Blueprint->UbergraphPages)
		{
			ScanGraph(Graph);
		}
		for (const TObjectPtr<UEdGraph>& Graph : Entry.Blueprint->FunctionGraphs)
		{
			ScanGraph(Graph);
		}
		for (const TObjectPtr<UEdGraph>& Graph : Entry.Blueprint->MacroGraphs)
		{
			ScanGraph(Graph);
		}
	}

	void RemoveVariables(FPortEntry& Entry)
	{
		for (const FName VariableName : {
			FName(TEXT("HUD")),
			FName(TEXT("WB_QuickSlots")),
			FName(TEXT("WB_BlockInfo")),
			FName(TEXT("CachedQuickSlots")) })
		{
			if (!FBlueprintEditorUtils::FindMemberVariableGuidByName(
				Entry.Blueprint, VariableName).IsValid())
			{
				continue;
			}

			UE_LOG(LogTemp, Display, TEXT("  VARIABLE %s::%s"),
				*Entry.Blueprint->GetName(), *VariableName.ToString());
			FBlueprintEditorUtils::RemoveVariableNodes(Entry.Blueprint, VariableName);
			FBlueprintEditorUtils::RemoveMemberVariable(Entry.Blueprint, VariableName);
		}
	}

	void RemoveFunctionGraphs(FPortEntry& Entry)
	{
		TArray<UEdGraph*> GraphsToRemove;
		for (const TObjectPtr<UEdGraph>& Graph : Entry.Blueprint->FunctionGraphs)
		{
			if (Graph && Graph->GetName() == TEXT("GetHUDRef"))
			{
				UE_LOG(LogTemp, Display, TEXT("  FUNCTION %s::%s"),
					*Entry.Blueprint->GetName(), *Graph->GetName());
				GraphsToRemove.Add(Graph);
			}
		}
		for (UEdGraph* Graph : GraphsToRemove)
		{
			FBlueprintEditorUtils::RemoveGraph(Entry.Blueprint, Graph);
		}

		// GetHUDRef is the only function of BPI_Inventory; the interface has no purpose once the
		// native HUD resolves the quick slots. Remove it from implementers so no generated stub
		// keeps the WB_HUD_C return type.
		TArray<FName> InterfacesToRemove;
		for (const FBPInterfaceDescription& Description : Entry.Blueprint->ImplementedInterfaces)
		{
			if (Description.Interface
				&& Description.Interface->GetName().Contains(TEXT("BPI_Inventory")))
			{
				InterfacesToRemove.Add(Description.Interface->GetFName());
			}
		}
		for (const FName& InterfaceName : InterfacesToRemove)
		{
			UE_LOG(LogTemp, Display, TEXT("  INTERFACE %s::%s"),
				*Entry.Blueprint->GetName(), *InterfaceName.ToString());
			FBlueprintEditorUtils::RemoveInterface(Entry.Blueprint, InterfaceName, false);
		}
	}

	void ProcessBlueprint(FPortEntry& Entry, const bool bApply)
	{
		UE_LOG(LogTemp, Display, TEXT("PORT %s %s"),
			bApply ? TEXT("APPLY") : TEXT("DRY"),
			*Entry.Blueprint->GetPathName());
		CollectNodes(Entry);
		UE_LOG(LogTemp, Display, TEXT("  MATCHES %d"), Entry.NodesToRemove.Num());

		if (!bApply)
		{
			return;
		}

		for (UEdGraphNode* Node : Entry.NodesToRemove)
		{
			if (IsValid(Node) && Node->GetGraph())
			{
				FBlueprintEditorUtils::RemoveNode(Entry.Blueprint, Node, true);
			}
		}
		RemoveVariables(Entry);
		RemoveFunctionGraphs(Entry);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Entry.Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Entry.Blueprint);
		if (Entry.Blueprint->Status == BS_Error)
		{
			GCompileFailed = true;
			UE_LOG(LogTemp, Error, TEXT("PORT compile failed for %s; asset not saved."),
				*Entry.Blueprint->GetPathName());
			return;
		}
		UPackageTools::SavePackagesForObjects({ Entry.Blueprint });
	}

	void LogReferencers()
	{
		FAssetRegistryModule& RegistryModule =
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		IAssetRegistry& Registry = RegistryModule.Get();

		for (const TCHAR* PackageName : { LegacyHudPackage, LegacyQuickSlotsPackage })
		{
			TArray<FName> Referencers;
			Registry.GetReferencers(FName(PackageName), Referencers);
			UE_LOG(LogTemp, Display, TEXT("PORT referencers of %s: %d"), PackageName, Referencers.Num());
			for (const FName& Referencer : Referencers)
			{
				UE_LOG(LogTemp, Display, TEXT("  REF %s"), *Referencer.ToString());
			}
		}
	}

	bool HasLegacyReferencers()
	{
		FAssetRegistryModule& RegistryModule =
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		IAssetRegistry& Registry = RegistryModule.Get();

		for (const TCHAR* PackageName : { LegacyHudPackage, LegacyQuickSlotsPackage })
		{
			TArray<FName> Referencers;
			Registry.GetReferencers(FName(PackageName), Referencers);
			for (const FName& Referencer : Referencers)
			{
				// WB_HUD references WB_QuickSlots as a child; both are deleted together.
				if (Referencer != FName(LegacyHudPackage)
					&& Referencer != FName(LegacyQuickSlotsPackage))
				{
					return true;
				}
			}
		}
		return false;
	}

	void DeleteLegacyAssets()
	{
		UObject* Hud = LoadObject<UObject>(nullptr, TEXT("/Game/General_Blueprints/UI/WB_HUD.WB_HUD"));
		UObject* QuickSlots = LoadObject<UObject>(
			nullptr, TEXT("/Game/General_Blueprints/UI/WB_QuickSlots.WB_QuickSlots"));
		if (!Hud || !QuickSlots)
		{
			UE_LOG(LogTemp, Warning, TEXT("PORT assets already missing."));
			return;
		}

		TArray<FAssetData> Assets;
		Assets.Add(FAssetData(Hud));
		Assets.Add(FAssetData(QuickSlots));
		const int32 Deleted = ObjectTools::DeleteAssets(Assets, false);
		UE_LOG(LogTemp, Display, TEXT("PORT delete result: %d"), Deleted);
	}

	void PortLegacyHud(const TArray<FString>& Args, UWorld* World)
	{
		const FString Mode = Args.Num() > 0 ? Args[0].ToLower() : TEXT("dry");
		UE_LOG(LogTemp, Display, TEXT("PORT mode=%s"), *Mode);

		if (Mode == TEXT("delete"))
		{
			LogReferencers();
			if (!HasLegacyReferencers())
			{
				DeleteLegacyAssets();
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("PORT delete skipped: referencers remain."));
			}
			return;
		}

		const bool bApply = Mode == TEXT("apply");
		GCompileFailed = false;

		TArray<FPortEntry> Entries;
		for (const TCHAR* Path : PortBlueprints)
		{
			UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, Path);
			if (!Blueprint)
			{
				UE_LOG(LogTemp, Warning, TEXT("PORT missing blueprint %s"), Path);
				continue;
			}
			FPortEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Blueprint = Blueprint;
		}

		for (FPortEntry& Entry : Entries)
		{
			ProcessBlueprint(Entry, bApply);
		}

		if (bApply)
		{
			// Second pass: BPI_Inventory's GetHUDRef removal can invalidate the interface stub
			// compiled into BP_HorrorCharacter. Recompile every Blueprint once more after all
			// node/variable/function removals so no generated class keeps the stale signature.
			for (FPortEntry& Entry : Entries)
			{
				FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Entry.Blueprint);
				FKismetEditorUtilities::CompileBlueprint(Entry.Blueprint);
				if (Entry.Blueprint->Status == BS_Error)
				{
					GCompileFailed = true;
					UE_LOG(LogTemp, Error,
						TEXT("PORT final compile failed for %s; asset not saved."),
						*Entry.Blueprint->GetPathName());
					continue;
				}
				UPackageTools::SavePackagesForObjects({ Entry.Blueprint });
			}
		}

		LogReferencers();
		if (bApply)
		{
			if (GCompileFailed)
			{
				UE_LOG(LogTemp, Warning, TEXT("PORT skipped asset deletion: compile failed."));
				return;
			}
			if (HasLegacyReferencers())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("PORT skipped asset deletion: referencers remain (see log above)."));
				return;
			}
			DeleteLegacyAssets();
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GPortLegacyHud(
		TEXT("mdw.Debug.PortLegacyHud"),
		TEXT("dry|apply: port the legacy WB_HUD/WB_QuickSlots references and delete the assets."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PortLegacyHud));
}

#endif // WITH_EDITOR
