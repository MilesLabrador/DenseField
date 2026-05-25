#include "NeRFVolRend.h"
#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "FNeRFVolRendModule"

void FNeRFVolRendModule::StartupModule()
{
    // FindPlugin uses the .uplugin filename (without extension), NOT the module name.
    // The file is NeRFVolRendPlugin.uplugin, so the lookup key is "NeRFVolRendPlugin".
    TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("NeRFVolRendPlugin"));
    if (!Plugin.IsValid())
    {
        UE_LOG(LogTemp, Error, TEXT("NeRFVolRend: Could not find plugin 'NeRFVolRendPlugin'. Shader directory not registered."));
        return;
    }

    FString ShaderDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders"));
    AddShaderSourceDirectoryMapping(TEXT("/Plugin/NeRFVolRend"), ShaderDir);
}

void FNeRFVolRendModule::ShutdownModule() {}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FNeRFVolRendModule, NeRFVolRend)
