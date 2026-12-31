// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class TheUnwrittenRules : ModuleRules
{
	public TheUnwrittenRules(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PoseSearch", "Chooser",
			"GameplayAbilities", "GameplayTags", "GameplayTasks", "AIModule", "UMG", "PhysicsCore"
		});

		PrivateDependencyModuleNames.AddRange(new[]
		{
			"AnimGraphRuntime", "BlendStack", "AnimationWarpingRuntime", "MotionWarping", "NavigationSystem",
			"SignificanceManager", "AnimationBudgetAllocator"
		});
		// Pose Search derived-data readiness is only queried in editor builds.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("UnrealEd");
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
