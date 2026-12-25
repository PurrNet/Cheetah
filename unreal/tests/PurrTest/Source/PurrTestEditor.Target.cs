using UnrealBuildTool;

public class PurrTestEditorTarget : TargetRules
{
	public PurrTestEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PurrTest");
	}
}
