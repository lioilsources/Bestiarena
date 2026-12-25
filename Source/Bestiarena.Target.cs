using UnrealBuildTool;

public class BestiarenaTarget : TargetRules
{
	public BestiarenaTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new[] { "BestiaSim", "BestiaGame" });
	}
}
