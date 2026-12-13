using UnrealBuildTool;

public class GetToGymEditorTarget : TargetRules
{
    public GetToGymEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("GetToGym");
    }
}
