#include "MixedPluginJSModuleLoader.h"
#include "Misc/Paths.h"

bool FMixedPluginJSModuleLoader::Search(
    const FString& RequiredDir, const FString& RequiredModule, FString& Path, FString& AbsolutePath)
{
    // First, try relative resolution near the requiring file.
    if (SearchModuleInDir(RequiredDir, RequiredModule, Path, AbsolutePath))
    {
        return true;
    }

    // Node-style upwards search when specifier is bare (no path) and not explicitly .js/.mjs
    if (RequiredDir != TEXT("") && !RequiredModule.GetCharArray().Contains('/') && !RequiredModule.EndsWith(TEXT(".js")) &&
        !RequiredModule.EndsWith(TEXT(".mjs")))
    {
        TArray<FString> PathFrags;
        RequiredDir.ParseIntoArray(PathFrags, TEXT("/"));
        PathFrags.Pop();
        while (PathFrags.Num() > 0)
        {
            if (!PathFrags.Last().Equals(TEXT("node_modules")))
            {
                if (SearchModuleInDir(FString::Join(PathFrags, TEXT("/")), RequiredModule, Path, AbsolutePath))
                {
                    return true;
                }
            }
            PathFrags.Pop();
        }
    }

    // Route Puerts core to Puerts plugin, others to ChatterSDK plugin
    const bool IsPuertsCore = RequiredModule.StartsWith(TEXT("puerts"));
    const FString& BaseContentDir = IsPuertsCore ? PuertsContentDir : ChatterContentDir;

    if (SearchModuleInDir(BaseContentDir / GetScriptRoot(), RequiredModule, Path, AbsolutePath))
    {
        return true;
    }

    // Fallback to project Content/JavaScript for compatibility
    return SearchModuleInDir(FPaths::ProjectContentDir() / TEXT("JavaScript"), RequiredModule, Path, AbsolutePath);
}

