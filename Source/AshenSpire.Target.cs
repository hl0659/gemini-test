// Copyright Ashen Spire. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class AshenSpireTarget : TargetRules
{
	public AshenSpireTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new string[]
		{
			"AshenCore",
			"AshenCombat",
			"AshenWorld"
		});
	}
}
