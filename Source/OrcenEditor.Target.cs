using UnrealBuildTool;

public class OrcenEditorTarget : TargetRules
{
    public OrcenEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("Orcen");
    }
}
