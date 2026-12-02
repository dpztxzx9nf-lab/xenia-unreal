using UnrealBuildTool;

public class Xenia : ModuleRules
{
	public Xenia(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "AIModule", "GameplayTasks", "NavigationSystem", "Slate", "SlateCore", "HTTP", "Sockets", "ApplicationCore", "NetCore", "RenderCore"
		});
	}
}
