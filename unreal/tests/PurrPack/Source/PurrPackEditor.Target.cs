using UnrealBuildTool;

public class PurrPackEditorTarget : TargetRules
{
	public PurrPackEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PurrPackEditor");
	}
}
