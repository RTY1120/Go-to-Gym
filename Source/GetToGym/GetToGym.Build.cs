using UnrealBuildTool;

public class GetToGym : ModuleRules
{
    public GetToGym(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new[] { "PhysicsCore", "EnhancedInput", "InputCore", "EngineSettings", "Slate", "SlateCore" });
    }
}
