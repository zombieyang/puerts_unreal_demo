using UnrealBuildTool;

public class ChatterSDK : ModuleRules
{
    public ChatterSDK(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new string[] {
            "Core",
            "CoreUObject",
            "Engine"
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
            "JsEnv", // Puerts JsEnv module
            "Puerts", // base Puerts module
            "UnrealEd", // editor-only since we run on editor startup
            "Projects" // for IPluginManager
        });
    }
}
