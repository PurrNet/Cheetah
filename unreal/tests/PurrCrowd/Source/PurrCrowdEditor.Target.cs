using UnrealBuildTool;

public class PurrCrowdEditorTarget : TargetRules
{
	public PurrCrowdEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PurrCrowd");
	}
}
