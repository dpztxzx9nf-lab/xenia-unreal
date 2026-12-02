using UnrealBuildTool;
using System.Collections.Generic;

public class XeniaTarget : TargetRules
{
	public XeniaTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Xenia");
	}
}
