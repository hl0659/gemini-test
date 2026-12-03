// Copyright Ashen Spire. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class AshenSpireTarget : TargetRules
{
	public AshenSpireTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.AddRange(new string[]
		{
			"AshenCore",
			"AshenCombat",
			"AshenWorld"
		});
	}
}
