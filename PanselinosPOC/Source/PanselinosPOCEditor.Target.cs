using UnrealBuildTool;

public class PanselinosPOCEditorTarget : TargetRules
{
	public PanselinosPOCEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PanselinosPOC");

		// MSVC 14.51 (VS 2026) est signalé incompatible avec UE 5.8 : on force VS 2022 / 14.44.
		WindowsPlatform.Compiler = WindowsCompiler.VisualStudio2022;
		WindowsPlatform.CompilerVersion = "14.44.35207";
	}
}
