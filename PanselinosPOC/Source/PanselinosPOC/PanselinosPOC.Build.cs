using UnrealBuildTool;

public class PanselinosPOC : ModuleRules
{
	public PanselinosPOC(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Les bancs ont des constantes en espace de noms anonyme : pas de fichiers « unity » groupés.
		bUseUnity = false;
		// Télémétrie (lot E0-11) : comptage des touches par un préprocesseur d'entrée Slate.
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "RenderCore", "RHI" });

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
