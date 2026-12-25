using UnrealBuildTool;

public class BestiaEditor : ModuleRules
{
	public BestiaEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "ToolsetCore", "ToolsetRegistry", "BestiaSim", "BestiaGame" });
	}
}
