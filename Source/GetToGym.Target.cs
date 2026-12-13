using UnrealBuildTool;

public class GetToGymTarget : TargetRules
{
    public GetToGymTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("GetToGym");
    }
}
