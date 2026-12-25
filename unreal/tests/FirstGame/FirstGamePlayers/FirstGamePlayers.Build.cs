using UnrealBuildTool;

public class FirstGamePlayers : ModuleRules
{
	public FirstGamePlayers(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "..", "FirstGame"));
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "FirstGame", "InputCore", "Purr" });
	}
}
