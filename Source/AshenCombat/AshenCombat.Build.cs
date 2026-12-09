// Copyright Ashen Spire. All Rights Reserved.

using UnrealBuildTool;

public class AshenCombat : ModuleRules
{
	public AshenCombat(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"AIModule",
			"NavigationSystem",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"Niagara",
			"AnimGraphRuntime",
			"CustomizableObject",
			"PhysicsCore",
			"ProceduralMeshComponent",
			"MotionWarping",
			"AshenCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AnimationCore",
			"Slate",
			"SlateCore",
			"Json",
			"JsonUtilities"
		});
	}
}
