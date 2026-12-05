using UnrealBuildTool;

public class PanselinosPOC : ModuleRules
{
	public PanselinosPOC(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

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
