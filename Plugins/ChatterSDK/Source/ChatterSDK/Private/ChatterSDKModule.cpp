// Minimal editor module that bootstraps a Puerts JS env and runs a plugin script.

#include "Modules/ModuleManager.h"

#include "PuertsNamespaceDef.h"
#include "JsEnv.h"
#include "JSModuleLoader.h"
#include "JSLogger.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "MixedPluginJSModuleLoader.h"
#include "HAL/IConsoleManager.h"
#include "PString.h"

class FChatterSDKModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
#if WITH_EDITOR
        // Create env at startup
        RestartJsEnv();

        // Register console command to restart env
        IConsoleManager::Get().RegisterConsoleCommand(
            TEXT("chattersdk.restart"),
            TEXT("Restart ChatterSDK JsEnv."),
            FConsoleCommandDelegate::CreateRaw(this, &FChatterSDKModule::RestartJsEnv)
        );
#endif
    }

    virtual void ShutdownModule() override
    {
        // Rely on Puerts to clean up websocket servers during JsEnv teardown
        JsEnv.Reset();
    }

private:
    TSharedPtr<PUERTS_NAMESPACE::FJsEnv> JsEnv;

    void RestartJsEnv()
    {
#if WITH_EDITOR
        // Rely on Puerts to clean up websocket servers during JsEnv teardown
        JsEnv.Reset();

        // Resolve both plugin content dirs
        FString ChatterContentDir = FPaths::ProjectContentDir();
        if (const TSharedPtr<IPlugin> ChatterPlugin = IPluginManager::Get().FindPlugin(TEXT("ChatterSDK")))
        {
            ChatterContentDir = ChatterPlugin->GetContentDir();
        }

        FString PuertsContentDir = FPaths::ProjectContentDir();
        if (const TSharedPtr<IPlugin> PuertsPlugin = IPluginManager::Get().FindPlugin(TEXT("Puerts")))
        {
            PuertsContentDir = PuertsPlugin->GetContentDir();
        }

        // Create JS env with mixed loader, routing core 'puerts/*' to Puerts plugin and other modules to ChatterSDK plugin.
        // Specify devtools inspector port for JsEnv (set >0 to enable)
        constexpr int DebugPort = 9229; // change if occupied in your setup
        JsEnv = MakeShared<PUERTS_NAMESPACE::FJsEnv>(
            std::make_shared<FMixedPluginJSModuleLoader>(ChatterContentDir, PuertsContentDir, TEXT("JavaScript")),
            std::make_shared<PUERTS_NAMESPACE::FDefaultLogger>(),
            DebugPort
        );
        UE_LOG(LogTemp, Display, TEXT("[ChatterSDK] JsEnv created with debug port %d"), DebugPort);

        JsEnv->Start(TEXT("ChatterEntry"));
#endif
    }
};

IMPLEMENT_MODULE(FChatterSDKModule, ChatterSDK)
