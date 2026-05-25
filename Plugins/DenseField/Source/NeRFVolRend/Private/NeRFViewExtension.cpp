#include "NeRFViewExtension.h"
#include "NeRFShaders.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "SceneTexturesConfig.h"   // FSceneTextureUniformParameters::SceneDepthTexture
FNeRFViewExtension::FNeRFViewExtension(const FAutoRegister& AutoRegister)
    : FSceneViewExtensionBase(AutoRegister)
{}

void FNeRFViewExtension::PostRenderBasePassDeferred_RenderThread(
    FRDGBuilder& GraphBuilder,
    FSceneView& InView,
    const FRenderTargetBindingSlots& /*RenderTargets*/,
    TRDGUniformBufferRef<FSceneTextureUniformParameters> SceneTextures)
{
    if (!GPUData || !RTResource || !RTDepthResource || Width <= 0 || Height <= 0) return;

    FTextureRHIRef OutputTextureRHI      = RTResource->GetRenderTargetTexture();
    FTextureRHIRef OutputDepthTextureRHI = RTDepthResource->GetRenderTargetTexture();
    if (!OutputTextureRHI.IsValid() || !OutputDepthTextureRHI.IsValid()) return;

    if (InView.bIsSceneCapture || InView.bIsReflectionCapture) return;

    FRDGTextureRef OutTex = GraphBuilder.RegisterExternalTexture(
        CreateRenderTarget(OutputTextureRHI, TEXT("NeRFOutput")));
    FRDGTextureRef OutDepthTex = GraphBuilder.RegisterExternalTexture(
        CreateRenderTarget(OutputDepthTextureRHI, TEXT("NeRFOutputDepth")));

    // --- Focal lengths from the projection matrix ----------------------------
    const FMatrix ProjMat = InView.ViewMatrices.GetProjectionMatrix();
    const float Fx = ProjMat.M[0][0] * Width  * 0.5f;
    const float Fy = ProjMat.M[1][1] * Height * 0.5f;

    // --- Convert UE5 camera pose → NeRF world coordinates -------------------
    //
    // UE5 world: x-forward, y-right, z-up (cm)
    // NeRF world: x-right, y-forward, z-up (NeRF units)
    //
    // InvViewMatrix row layout (UE5, row-major):
    //   Row 0: camera right  in UE5 world (unit vector)
    //   Row 1: camera up     in UE5 world (unit vector)
    //   Row 2: camera forward in UE5 world (unit vector, view-space +Z = forward)
    //   Row 3: camera position in UE5 world (cm)
    //
    // NeRF CamTransform rows expected by the shader:
    //   Row 0: right  in NeRF world
    //   Row 1: up     in NeRF world
    //   Row 2: back   in NeRF world (= -forward, because ray_dir_cam.z = -1)
    //   Row 3: origin in NeRF world (NeRF units)
    //
    // Axis permutation: NeRF_X = UE5_Y (right→right)
    //                   NeRF_Y = UE5_X (fwd→fwd in NeRF Y convention)
    //                   NeRF_Z = UE5_Z (up→up)
    const FMatrix& IV = InView.ViewMatrices.GetInvViewMatrix();

    auto UE2NeRF = [](float ue_x, float ue_y, float ue_z) -> FVector3f
    {
        return FVector3f(ue_y, ue_x, ue_z);   // swap x and y
    };

    FVector3f NeRFRight = UE2NeRF(IV.M[0][0], IV.M[0][1], IV.M[0][2]);
    FVector3f NeRFUp    = UE2NeRF(IV.M[1][0], IV.M[1][1], IV.M[1][2]);
    // Forward (row 2) → negate to get NeRF "back" (camera looks along -Z)
    FVector3f NeRFBack  = -UE2NeRF(IV.M[2][0], IV.M[2][1], IV.M[2][2]);
    // Position: subtract NeRF scene origin (cm), scale to NeRF units, permute axes
    float rel_x = IV.M[3][0] - NeRFOriginInWorld.X;
    float rel_y = IV.M[3][1] - NeRFOriginInWorld.Y;
    float rel_z = IV.M[3][2] - NeRFOriginInWorld.Z;
    FVector3f NeRFPos = UE2NeRF(rel_x, rel_y, rel_z) / CmPerNeRFUnit;

    FMatrix44f NeRFCamMat;
    NeRFCamMat.M[0][0] = NeRFRight.X; NeRFCamMat.M[0][1] = NeRFRight.Y; NeRFCamMat.M[0][2] = NeRFRight.Z; NeRFCamMat.M[0][3] = 0.f;
    NeRFCamMat.M[1][0] = NeRFUp.X;    NeRFCamMat.M[1][1] = NeRFUp.Y;    NeRFCamMat.M[1][2] = NeRFUp.Z;    NeRFCamMat.M[1][3] = 0.f;
    NeRFCamMat.M[2][0] = NeRFBack.X;  NeRFCamMat.M[2][1] = NeRFBack.Y;  NeRFCamMat.M[2][2] = NeRFBack.Z;  NeRFCamMat.M[2][3] = 0.f;
    NeRFCamMat.M[3][0] = NeRFPos.X;   NeRFCamMat.M[3][1] = NeRFPos.Y;   NeRFCamMat.M[3][2] = NeRFPos.Z;   NeRFCamMat.M[3][3] = 1.f;

    NeRF_RenderFrame(GraphBuilder, InView, *GPUData, OutTex, OutDepthTex,
                     Fx, Fy, Width, Height,
                     StepSize, SigmaThresh, StopThresh,
                     CmPerNeRFUnit,
                     NeRFCamMat);
}
