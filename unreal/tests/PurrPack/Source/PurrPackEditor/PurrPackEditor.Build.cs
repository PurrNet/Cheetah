using UnrealBuildTool;

public class PurrPackEditor : ModuleRules
{
	public PurrPackEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Purr", "PurrPack", "UnrealEd" });
	}
}
