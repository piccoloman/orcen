using UnrealBuildTool;

public class OrcenTarget : TargetRules
{
    public OrcenTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("Orcen");
    }
}
