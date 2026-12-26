using UnrealBuildTool;

public class BestiaGame : ModuleRules
{
	public BestiaGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "Json", "ImageWrapper", "RenderCore", "RHI", "AssetRegistry" });
		// BestiaData.h (public) hands Data/ to the core, so modules that use it see the core's headers too
		PublicDependencyModuleNames.Add("BestiaSim");
		// Data/ is read as text at run time (fight data, skeletons): staged next to the game as loose files
		RuntimeDependencies.Add("$(ProjectDir)/Data/...", StagedFileType.NonUFS);
	}
}
