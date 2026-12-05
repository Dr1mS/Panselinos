using UnrealBuildTool;

public class PanselinosPOCEditorTarget : TargetRules
{
	public PanselinosPOCEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PanselinosPOC");

		// UE 5.8 préfère MSVC 14.50 (VS 2026 18.0) ou 14.44 (VS 2022 17.14) ; on a 14.51, hors liste et signalé cassant, donc on force VS 2022.
		WindowsPlatform.Compiler = WindowsCompiler.VisualStudio2022;
	}
}
