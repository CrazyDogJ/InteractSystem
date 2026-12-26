using UnrealBuildTool;

public class InteractSystem : ModuleRules
{
    public InteractSystem(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UMG", "GameplayAbilities", "GameplayTags", "GameplayTasks"
        });
        PrivateDependencyModuleNames.AddRange(new[] { "StencilManager", "NetCore" });
        if (Target.bBuildEditor)
        {
            // Dedicated PIE transport test only.
            PrivateDependencyModuleNames.AddRange(new[] { "CQTest", "UnrealEd" });
            SetupIrisSupport(Target);
        }
    }
}
