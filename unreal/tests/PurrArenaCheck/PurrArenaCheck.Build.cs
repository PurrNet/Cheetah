using UnrealBuildTool;

public class PurrArenaCheck : ModuleRules
{
	public PurrArenaCheck(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ImageCore", "InputCore", "Purr", "PurrArena", "PurrEditor", "Slate", "SlateCore", "UnrealEd" });
	}
}
