
using UnrealBuildTool;
using System.Collections.Generic;

public class BlockPitTarget : TargetRules
{
	public BlockPitTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("BlockPit");
		if (Target.Platform == UnrealTargetPlatform.Win64) return;
		AdditionalLinkerArguments = "-Wl,--wrap=__cxa_throw"; // logs exceptions, see BlockPit.cpp
		if (Target.Configuration != UnrealTargetConfiguration.Shipping) return;
		// The release build leaves out functions that nothing uses.
		bOverrideBuildEnvironment = true;
		AdditionalCompilerArguments = "-ffunction-sections -fdata-sections";
		AdditionalLinkerArguments += " -Wl,--gc-sections -Wl,--icf=safe";
	}
}
