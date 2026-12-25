using UnrealBuildTool;

public class BestiaSim : ModuleRules
{
	public BestiaSim(ReadOnlyTargetRules Target) : base(Target)
	{
		// Core is only for the IMPLEMENT_MODULE macro in BestiaSimModule.cpp
		PrivateDependencyModuleNames.Add("Core");
		// precise FP needs the module's own PCH (proven in SjezdUE); the core is integer-only, this is a second fence
		PCHUsage = PCHUsageMode.NoSharedPCHs;
		PrivatePCHHeaderFile = "Private/BestiaSimPCH.h";
		FPSemantics = FPSemanticsMode.Precise;
		// simcli compiles every file on its own; the engine build does the same, so helpers in anonymous namespaces
		// of different files can never collide
		bUseUnity = false;
	}
}
