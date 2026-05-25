#pragma once
#include "CoreMinimal.h"
#include "SceneViewExtension.h"      // FSceneViewExtensionBase (Engine, public)
#include "SceneTexturesConfig.h"     // FSceneTextureUniformParameters (Engine, public)
#include "Engine/TextureRenderTarget2D.h"

struct FNeRFGPUData;

class FNeRFViewExtension : public FSceneViewExtensionBase
{
public:
    explicit FNeRFViewExtension(const FAutoRegister& AutoRegister);

    // Required overrides (no-ops)
    void SetupViewFamily(FSceneViewFamily&) override {}
    void SetupView(FSceneViewFamily&, FSceneView&) override {}
    void BeginRenderViewFamily(FSceneViewFamily&) override {}

    // PostRenderBasePassDeferred fires after the depth pre-pass and all opaque
    // geometry — depth is fully written. FSceneTextureUniformParameters is
    // declared in public SceneTexturesConfig.h so no private headers needed.
    void PostRenderBasePassDeferred_RenderThread(
        FRDGBuilder& GraphBuilder,
        FSceneView& InView,
        const FRenderTargetBindingSlots& RenderTargets,
        TRDGUniformBufferRef<FSceneTextureUniformParameters> SceneTextures) override;

    // Set by UNeRFRenderComponent on the game thread each tick.
    // RTResource is set via GameThread_GetRenderTargetResource() — the pointer
    // itself is stable once the render target is initialized, and the RHI texture
    // is only accessed inside PostRenderBasePassDeferred_RenderThread (render thread).
    TSharedPtr<FNeRFGPUData, ESPMode::ThreadSafe> GPUData;
    FTextureRenderTargetResource* RTResource = nullptr;
    FTextureRenderTargetResource* RTDepthResource = nullptr;

    float StepSize    = 1e-4f;
    float SigmaThresh = 0.01f;
    float StopThresh  = 0.01f;
    int   Width       = 0;
    int   Height      = 0;

    // Coordinate-space parameters (set each tick by UNeRFRenderComponent)
    FVector NeRFOriginInWorld = FVector(0.f, 0.f, 0.f);  // cm
    float   CmPerNeRFUnit     = 100.f;
};
