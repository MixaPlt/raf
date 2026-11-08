// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class Raf : ModuleRules
{
	public Raf(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"PhysicsCore",
			"OnlineSubsystem",
			"OnlineSubsystemUtils",
			"DeveloperSettings",
			"SlateCore",
			"GameplayTags"
		});

		PublicIncludePaths.AddRange(new string[] {
			"Raf",
			"Raf/Vehicles",
			"Raf/VehicleParts",
			"Raf/Interaction",
			"Raf/Online",
			"Raf/Inventory",
			"Raf/UI",
			"Raf/Settings"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
	}
}
