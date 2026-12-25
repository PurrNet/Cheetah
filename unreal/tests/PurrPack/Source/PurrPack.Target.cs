using UnrealBuildTool;

public class PurrPackTarget : TargetRules
{
	public PurrPackTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PurrPack");
	}
}
