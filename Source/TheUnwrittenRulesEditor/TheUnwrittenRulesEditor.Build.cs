using UnrealBuildTool;

public class TheUnwrittenRulesEditor : ModuleRules
{
	public TheUnwrittenRulesEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "TheUnwrittenRules", "AssetRegistry",
			"AnimationBlueprintLibrary", "IKRig", "UnrealEd", "PoseSearch", "AnimGraphRuntime", "AnimationWarpingRuntime",
			"Chooser", "GameplayTags", "GameplayAbilities", "GameplayTasks", "AIModule",
			"PropertyEditor", "Slate", "SlateCore"
		});
	}
}
