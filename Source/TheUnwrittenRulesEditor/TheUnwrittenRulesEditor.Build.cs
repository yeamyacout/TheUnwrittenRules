using UnrealBuildTool;

public class TheUnwrittenRulesEditor : ModuleRules
{
	// 配置编辑器工具和自动化测试的模块依赖。
	public TheUnwrittenRulesEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "TheUnwrittenRules", "AssetRegistry",
			"AnimationBlueprintLibrary", "IKRig", "UnrealEd", "PoseSearch", "AnimGraphRuntime", "AnimationWarpingRuntime",
			"Chooser", "GameplayTags", "GameplayAbilities", "GameplayTasks", "AIModule", "NavigationSystem",
			"PropertyEditor", "Slate", "SlateCore"
		});
	}
}
