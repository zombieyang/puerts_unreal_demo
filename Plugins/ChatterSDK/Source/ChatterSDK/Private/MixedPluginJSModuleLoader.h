#pragma once

#include "PuertsNamespaceDef.h"
#include "JSModuleLoader.h"

// A loader that resolves Puerts core modules from the Puerts plugin Content/JavaScript,
// and resolves other modules from the ChatterSDK plugin Content/JavaScript.
class FMixedPluginJSModuleLoader : public PUERTS_NAMESPACE::DefaultJSModuleLoader
{
public:
    FMixedPluginJSModuleLoader(const FString& InChatterContentDir, const FString& InPuertsContentDir, const FString& InScriptRoot)
        : PUERTS_NAMESPACE::DefaultJSModuleLoader(InScriptRoot)
        , ChatterContentDir(InChatterContentDir)
        , PuertsContentDir(InPuertsContentDir)
    {}

    virtual bool Search(const FString& RequiredDir, const FString& RequiredModule, FString& Path, FString& AbsolutePath) override;

private:
    FString ChatterContentDir;
    FString PuertsContentDir;
};

