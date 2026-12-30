using System.IO;
using UnrealBuildTool;

public class PurrTest : ModuleRules
{
	public PurrTest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "AIModule", "AnimGraph", "AnimGraphRuntime", "ApplicationCore", "AssetRegistry", "BlueprintGraph", "Core", "CoreUObject", "DataLayerEditor", "Engine", "EnhancedInput", "GameProjectGeneration", "HTTP", "InputCore", "Json", "Landscape", "MessageLog", "NavigationSystem", "Navmesh", "Paper2D", "PhysicsCore", "PlacementMode","Projects", "PropertyEditor", "Purr", "PurrEditor", "PurrGraph", "PurrNetEditor", "RenderCore", "RHI", "SceneOutliner", "Slate", "SlateCore", "Sockets","ToolMenus", "UnrealEd" });
		PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "..", "..", "Plugins", "Purr", "Source", "PurrEditor", "Private"));
		PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "..", "..", "Plugins", "PurrNet", "Source", "PurrNetEditor", "Private"));
	}
}
