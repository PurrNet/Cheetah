using UnrealBuildTool;

public class FirstGameEditor : ModuleRules
{
	public FirstGameEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "..", "FirstGame"));
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "FirstGame", "Purr", "UnrealEd" });
	}
}
