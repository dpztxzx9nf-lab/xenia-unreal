using UnrealBuildTool;
using System.Collections.Generic;

public class XeniaEditorTarget : TargetRules
{
	public XeniaEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Xenia");
	}
}
