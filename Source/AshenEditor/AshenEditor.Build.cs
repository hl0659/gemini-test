// Copyright Ashen Spire. All Rights Reserved.

using UnrealBuildTool;

public class AshenEditor : ModuleRules
{
	public AshenEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"AshenCore",
			"AshenCombat",
			"AshenWorld"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"SlateCore",
			"AssetTools",
			"EditorScriptingUtilities",
			"AnimGraph",
			"AnimGraphRuntime",
			"BlueprintGraph",
			"Kismet",
			"MotionWarping",
			"PhysicsUtilities",
			"RenderCore",
			"Niagara",
			"NiagaraEditor",
			"NiagaraCore",
			"MetasoundEngine",
			"MetasoundFrontend",
			"MetasoundGraphCore",
			"MetasoundEditor",
			"CustomizableObject",
			"CustomizableObjectEditor",
			"ClothingSystemRuntimeInterface",
			"ClothingSystemRuntimeCommon",
			"ClothingSystemEditorInterface",
			"ClothingSystemEditor",
			"ChaosCloth",
			"Json",
			"JsonUtilities",
			"GameplayTags",
			"AIModule",
			"NavigationSystem",
			"StateTreeModule",
			"StateTreeEditorModule",
			"GameplayStateTreeModule",
			"PropertyBindingUtils"
		});
	}
}
