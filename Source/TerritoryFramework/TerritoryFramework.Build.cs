using UnrealBuildTool;

public class TerritoryFramework : ModuleRules
{
	public TerritoryFramework(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayAbilities",
			"GameplayTasks",
			"GameplayTags",
			"AIModule",
			"UMG",
			"CommonUI",
			"EnhancedInput",
			"NavigationSystem",
			"ChaosVehicles",
			"ContextualAnimation",
			"NarrativeArsenal",
			"NarrativeCommonUI",
			"NarrativeSaveSystem",
			"NP_SkillTrees",
			"MassSpawner",
			"MassEntity"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"CinematicCamera",
			"LevelSequence",
			"MovieScene",
			"DeveloperSettings",
			"Projects",
			"HairStrandsCore",
			"ZoneGraph",
			"ZoneGraphAnnotations",
			"InputCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore"
		});

		// Optional: Gameplay Debugger support
		if (Target.bBuildDeveloperTools)
		{
			PrivateDependencyModuleNames.Add("GameplayDebugger");
			PublicDefinitions.Add("WITH_GAMEPLAY_DEBUGGER=1");
		}
		else
		{
			PublicDefinitions.Add("WITH_GAMEPLAY_DEBUGGER=0");
		}
	}
}
