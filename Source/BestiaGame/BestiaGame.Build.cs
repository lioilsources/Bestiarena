using UnrealBuildTool;

public class BestiaGame : ModuleRules
{
	public BestiaGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "BestiaSim" });
	}
}
