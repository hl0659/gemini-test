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
			"GameplayTags",
			"PCG",
			"AshenCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
		});
	}
}
