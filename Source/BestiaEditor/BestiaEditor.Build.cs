using UnrealBuildTool;

public class BestiaEditor : ModuleRules
{
	public BestiaEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UnrealEd", "AssetTools", "ToolsetCore", "ToolsetRegistry", "BestiaSim", "BestiaGame" });
	}
}
