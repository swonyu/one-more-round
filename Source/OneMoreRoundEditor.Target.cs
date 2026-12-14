using UnrealBuildTool;

public class OneMoreRoundEditorTarget : TargetRules
{
    public OneMoreRoundEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("OneMoreRound");
    }
}
