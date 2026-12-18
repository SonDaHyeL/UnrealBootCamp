// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

using UnrealBuildTool;

public class CtrlF4 : ModuleRules
{
	public CtrlF4(ReadOnlyTargetRules Target) : base(Target)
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

		PrivateDependencyModuleNames.AddRange(new string[] { });

		PublicIncludePaths.AddRange(new string[] {
			"CtrlF4",
			"CtrlF4/Variant_Platforming",
			"CtrlF4/Variant_Platforming/Animation",
			"CtrlF4/Variant_Combat",
			"CtrlF4/Variant_Combat/AI",
			"CtrlF4/Variant_Combat/Animation",
			"CtrlF4/Variant_Combat/Gameplay",
			"CtrlF4/Variant_Combat/Interfaces",
			"CtrlF4/Variant_Combat/UI",
			"CtrlF4/Variant_SideScrolling",
			"CtrlF4/Variant_SideScrolling/AI",
			"CtrlF4/Variant_SideScrolling/Gameplay",
			"CtrlF4/Variant_SideScrolling/Interfaces",
			"CtrlF4/Variant_SideScrolling/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
