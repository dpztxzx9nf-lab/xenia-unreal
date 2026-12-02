using UnrealBuildTool;
using System.Collections.Generic;

// True dedicated server (no rendering or client code). Needs a source-built engine: the Epic Games Launcher engine
// refuses Server targets. Until then the always-on server is the Game build run headless:
//   Xenia.sh /Game/XeniaSlice?listen -XeniaServer -nullrhi -nosound -unattended -log
// (server scripts are kept private; see Tools/server/README.md). The game code treats both the same way (Xenia::IsServerProcess).
public class XeniaServerTarget : TargetRules
{
	public XeniaServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Xenia");
	}
}
