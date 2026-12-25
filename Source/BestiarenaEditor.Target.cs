using UnrealBuildTool;

public class BestiarenaEditorTarget : TargetRules
{
	public BestiarenaEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new[] { "BestiaSim", "BestiaGame", "BestiaEditor" });
	}
}
