using UnrealBuildTool;

public class PurrArenaGuest : ModuleRules
{
	public PurrArenaGuest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Purr", "PurrArena" });
	}
}
