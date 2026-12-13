// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class Lamplighter : ModuleRules
{
	public Lamplighter(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "InputCore", "ProceduralMeshComponent", "UMG", "Slate", "SlateCore", "AIModule", "NavigationSystem", "EnhancedInput", "CommonUI", "CommonInput", "StateTreeModule", "GameplayStateTreeModule", "GameplayAbilities", "GameplayTasks", "GameplayTags", "CelestialVault", "DaySequence" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Niagara", "EngineCameras", "RenderCore", "RHI", "Json", "AudioExtensions" });

		if (Target.bBuildEditor)
		{
			// Editor-only Blueprint graph audit and legacy HUD port.
			PrivateDependencyModuleNames.AddRange(
				new string[] { "BlueprintGraph", "UnrealEd", "AssetRegistry", "InputBlueprintNodes" });
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
