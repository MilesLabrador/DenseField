#include "NeRFRenderComponent.h"
#include "NeRFShaders.h"
#include "NeRFViewExtension.h"
#include "N3TreeLoader.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "SceneViewExtension.h"

UNeRFRenderComponent::UNeRFRenderComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

void UNeRFRenderComponent::BeginPlay()
{
    Super::BeginPlay();

    // The compute shader writes to RT_NeRF via RWTexture2D (UAV).
    // UTextureRenderTarget2D is not created with TexCreate_UAV by default —
    // force the flag on before the resource is used, then reinitialize.
    if (NeRFRenderTarget && !NeRFRenderTarget->bCanCreateUAV)
    {
        NeRFRenderTarget->bCanCreateUAV = true;
        NeRFRenderTarget->UpdateResource();
    }

    // Create the view extension — it self-registers with the renderer
    ViewExtension = FSceneViewExtensions::NewExtension<FNeRFViewExtension>();

    if (bLoadOnBeginPlay && !NpzFilePath.IsEmpty())
        LoadTree();
}

void UNeRFRenderComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    // Release the extension so it stops rendering after the component is gone
    ViewExtension.Reset();
    Super::EndPlay(Reason);
}

void UNeRFRenderComponent::LoadTree()
{
    const std::string path = TCHAR_TO_UTF8(*NpzFilePath);

    nerf::N3Tree tree;
    try {
        tree = nerf::load_n3tree(path);
    } catch (const std::exception& e) {
        UE_LOG(LogTemp, Error, TEXT("[NeRF] Failed to load '%s': %s"),
               *NpzFilePath, UTF8_TO_TCHAR(e.what()));
        return;
    }

    TArray<int32> child(tree.child.data(), tree.child.size());
    TArray<float> data (tree.data.data(),  tree.data.size());

    GPUData = NeRF_UploadTree(
        child, data,
        tree.offset, tree.scale,
        tree.N, tree.N3, tree.data_dim,
        tree.data_format.basis_dim,
        tree.data_format.format == nerf::BasisFormat::SH ? 1 : 0);

    bTreeLoaded = true;
    UE_LOG(LogTemp, Log, TEXT("[NeRF] Loaded: capacity=%d  data_dim=%d"),
           tree.capacity, tree.data_dim);
}

void UNeRFRenderComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                          FActorComponentTickFunction* Func)
{
    Super::TickComponent(DeltaTime, TickType, Func);

    if (!bAutoRender || !bTreeLoaded || !NeRFRenderTarget || !ViewExtension) return;

    // Push current settings to the view extension each tick (game thread safe)
    ViewExtension->GPUData        = GPUData;
    ViewExtension->StepSize       = StepSize;
    ViewExtension->SigmaThresh    = SigmaThreshold;
    ViewExtension->StopThresh     = StopThreshold;
    ViewExtension->Width     = NeRFRenderTarget->SizeX;
    ViewExtension->Height    = NeRFRenderTarget->SizeY;
    // GameThread_GetRenderTargetResource() is the game-thread-safe accessor.
    // The actual RHI texture is resolved on the render thread inside the extension.
    ViewExtension->RTResource         = NeRFRenderTarget->GameThread_GetRenderTargetResource();
    ViewExtension->RTDepthResource    = NeRFDepthRenderTarget ? NeRFDepthRenderTarget->GameThread_GetRenderTargetResource() : nullptr;
    ViewExtension->NeRFOriginInWorld  = NeRFOriginInWorld;
    ViewExtension->CmPerNeRFUnit      = CmPerNeRFUnit;
}

void UNeRFRenderComponent::RenderFrame()
{
    // Manual trigger — just drive the same tick path
    TickComponent(0.f, LEVELTICK_All, nullptr);
}
