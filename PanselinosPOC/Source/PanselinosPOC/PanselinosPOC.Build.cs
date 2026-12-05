using UnrealBuildTool;

public class PanselinosPOC : ModuleRules
{
	public PanselinosPOC(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Les bancs ont des constantes en espace de noms anonyme : pas de fichiers « unity » groupés.
		bUseUnity = false;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"CesiumRuntime",
			"ProceduralMeshComponent",
			"Json"
		});
	}
}
