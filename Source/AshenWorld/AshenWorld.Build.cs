// Copyright Ashen Spire. All Rights Reserved.

using UnrealBuildTool;

public class AshenWorld : ModuleRules
{
	public AshenWorld(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayAbilities",
			"GameplayTags",
			"PCG",
			"Niagara",
			"AshenCore",
			"AshenCombat"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"AudioMixer",
			"InputCore",
			"EnhancedInput",
			"Slate",
			"SlateCore",
			"Json",
			"JsonUtilities",
			"AIModule",
			"NavigationSystem",
			"ClothingSystemRuntimeInterface",
			"ImageWrapper"
		});
	}
}
