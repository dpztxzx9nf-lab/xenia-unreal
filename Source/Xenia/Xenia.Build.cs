using UnrealBuildTool;

public class Xenia : ModuleRules
{
	public Xenia(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "AIModule", "GameplayTasks", "NavigationSystem", "Slate", "SlateCore", "HTTP", "Sockets", "ApplicationCore", "NetCore", "RenderCore", "RHI", "Json", "ProceduralMeshComponent", "PhysicsCore"
		});
		if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.Add("Crypt32.lib");   // DPAPI for the account token
	}
}
