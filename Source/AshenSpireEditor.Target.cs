// Copyright Ashen Spire. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class AshenSpireEditorTarget : TargetRules
{
	public AshenSpireEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new string[]
		{
			"AshenCore",
			"AshenCombat",
			"AshenWorld",
			"AshenEditor"
		});
	}
}
