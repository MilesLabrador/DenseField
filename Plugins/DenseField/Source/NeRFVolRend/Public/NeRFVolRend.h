#pragma once
// NeRFVolRend.h — UE5 module declaration

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FNeRFVolRendModule : public IModuleInterface {
public:
    void StartupModule()  override;
    void ShutdownModule() override;
};
