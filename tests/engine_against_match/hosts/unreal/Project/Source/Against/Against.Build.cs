using System.IO;
using UnrealBuildTool;

// The harness and the cases, alike in both projects. The match's has the plugin beside it, the engine's has the names simulated
// code is written with as Unreal's own calls (Plain)
public class Against : ModuleRules
{
	public Against(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false; // A case's own names are its file's
		PrivateDependencyModuleNames.AddRange(new[] { "AnimGraph", "AnimGraphRuntime", "BlueprintGraph", "Core", "CoreUObject", "Engine", "InputCore", "Json", "MeshDescription", "PhysicsCore", "StaticMeshDescription", "UnrealEd" });
		if (Directory.Exists(Path.Combine(ModuleDirectory, "..", "..", "Plugins", "Purr"))) PrivateDependencyModuleNames.AddRange(new[] { "Purr", "PurrEditor", "PurrGraph" });
		PrivateIncludePaths.Add(ModuleDirectory);
		foreach (string Folder in Directory.GetDirectories(ModuleDirectory, "*", SearchOption.AllDirectories)) PrivateIncludePaths.Add(Folder);
	}
}
