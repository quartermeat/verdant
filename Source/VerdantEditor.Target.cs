using UnrealBuildTool;

public class VerdantEditorTarget : TargetRules
{
    public VerdantEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("Verdant");
    }
}
