using UnrealBuildTool;

public class OneMoreRoundTarget : TargetRules
{
    public OneMoreRoundTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("OneMoreRound");
    }
}
