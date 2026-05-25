#pragma once
// NeRFShaders.h — UE5.7 pixel shader class + GPU resource helpers.
//
// Uses a pixel shader (not compute) for the NeRF ray march so that the
// hardware depth-stencil texture can be read correctly on all platforms
// including Metal, which does not support depth texture SRV access in
// compute kernels.  Fragment shaders can read depth textures natively.

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "ShaderParameterStruct.h"
#include "ShaderParameters.h"
#include "RHI.h"
#include "RHIResources.h"         // FRHIBufferCreateDesc, FRHIViewDesc
#include "RenderGraphUtils.h"     // AllocatePooledBuffer, FRDGBufferDesc
#include "RenderGraphBuilder.h"
#include "RenderGraphResources.h" // TRefCountPtr<FRDGPooledBuffer>
#include "SceneTexturesConfig.h"  // FSceneTextureUniformParameters, GetParameters()
#include "PixelShaderUtils.h"     // FPixelShaderUtils::AddFullscreenPass

// ---------------------------------------------------------------------------
// Constant buffer structs — layout matches NeRFTypes.ush cbuffers exactly.
// UB_CB_DEFINITION_START in the shader declares the same cbuffers; UE5 binds
// C++ data to them at runtime by matching the registered binding names.
// IMPLEMENT_GLOBAL_SHADER_PARAMETER_STRUCT is in NeRFShaders.cpp.
// ---------------------------------------------------------------------------
BEGIN_GLOBAL_SHADER_PARAMETER_STRUCT(FNeRFTreeConstants, )
    SHADER_PARAMETER(FVector3f, TreeOffset)
    SHADER_PARAMETER(float,     _pad0)
    SHADER_PARAMETER(FVector3f, TreeScale)
    SHADER_PARAMETER(float,     _pad1)
    SHADER_PARAMETER(int32,     N)
    SHADER_PARAMETER(int32,     N3)
    SHADER_PARAMETER(int32,     DataDim)
    SHADER_PARAMETER(int32,     BasisDim)
    SHADER_PARAMETER(int32,     BasisFormat)
    SHADER_PARAMETER(FIntVector3, _pad2)
END_GLOBAL_SHADER_PARAMETER_STRUCT()

BEGIN_GLOBAL_SHADER_PARAMETER_STRUCT(FNeRFCameraConstants, )
    SHADER_PARAMETER(float,      CamFx)
    SHADER_PARAMETER(float,      CamFy)
    SHADER_PARAMETER(int32,      CamWidth)
    SHADER_PARAMETER(int32,      CamHeight)
    SHADER_PARAMETER(FMatrix44f, CamTransform)
END_GLOBAL_SHADER_PARAMETER_STRUCT()

BEGIN_GLOBAL_SHADER_PARAMETER_STRUCT(FNeRFRenderOptions, )
    SHADER_PARAMETER(float,     StepSize)
    SHADER_PARAMETER(float,     SigmaThresh)
    SHADER_PARAMETER(float,     StopThresh)
    SHADER_PARAMETER(float,     Background)
    SHADER_PARAMETER(FVector4f, RenderBboxMin)
    SHADER_PARAMETER(FVector4f, RenderBboxMax)
    SHADER_PARAMETER(int32,     BasisMin)
    SHADER_PARAMETER(int32,     BasisMax)
    SHADER_PARAMETER(float,     CmPerNeRFUnit)
    SHADER_PARAMETER(float,     _pad3)
END_GLOBAL_SHADER_PARAMETER_STRUCT()

// ---------------------------------------------------------------------------
// Pixel shader — fullscreen pass does the NeRF ray march.
// Depth is read via a standalone Texture2D<float> SceneDepth binding using
// SampleLevel() (not Load()), which correctly reads hardware depth-format
// textures on Metal (same as DiaphragmDOF / DOFSetup.usf line 267).
// ---------------------------------------------------------------------------
class FNeRFVolumeRenderPS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FNeRFVolumeRenderPS);
    SHADER_USE_PARAMETER_STRUCT(FNeRFVolumeRenderPS, FGlobalShader);

public:
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<int>,   TreeChild)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, TreeData)
        SHADER_PARAMETER_STRUCT_REF(FNeRFTreeConstants,   NeRFTreeConstants)
        SHADER_PARAMETER_STRUCT_REF(FNeRFCameraConstants, NeRFCameraConstants)
        SHADER_PARAMETER_STRUCT_REF(FNeRFRenderOptions,   NeRFRenderOptions)
        SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
        RENDER_TARGET_BINDING_SLOTS()
    END_SHADER_PARAMETER_STRUCT()

    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform, ERHIFeatureLevel::SM5);
    }
};

// (IMPLEMENT_GLOBAL_SHADER_PARAMETER_STRUCT + IMPLEMENT_GLOBAL_SHADER are in NeRFShaders.cpp)

// ---------------------------------------------------------------------------
// GPU data — stores pooled buffers (TRefCountPtr so RDG can track lifetime)
// ---------------------------------------------------------------------------
struct FNeRFGPUData
{
    TRefCountPtr<FRDGPooledBuffer> ChildPooled;
    TRefCountPtr<FRDGPooledBuffer> DataPooled;

    float Offset[3], Scale[3];
    int32 N, N3, DataDim, BasisDim, BasisFormat;
};

// ---------------------------------------------------------------------------
// Upload helper — uses UE5.7 AllocatePooledBuffer + new RHI buffer API
// ---------------------------------------------------------------------------
inline TSharedPtr<FNeRFGPUData, ESPMode::ThreadSafe> NeRF_UploadTree(
    const TArray<int32>& Child, const TArray<float>& Data,
    float Offset[3], float Scale[3],
    int N, int N3, int DataDim, int BasisDim, int BasisFormat)
{
    auto GPU = MakeShared<FNeRFGPUData, ESPMode::ThreadSafe>();
    GPU->N = N; GPU->N3 = N3; GPU->DataDim = DataDim;
    GPU->BasisDim = BasisDim; GPU->BasisFormat = BasisFormat;
    for (int i = 0; i < 3; ++i) { GPU->Offset[i] = Offset[i]; GPU->Scale[i] = Scale[i]; }

    ENQUEUE_RENDER_COMMAND(NeRFUpload)(
        [GPU, Child, Data](FRHICommandListImmediate& RHI)
    {
        auto Upload = [&](const void* Src, uint32 Stride, uint32 Count,
                          TRefCountPtr<FRDGPooledBuffer>& Pooled, const TCHAR* Name)
        {
            FRDGBufferDesc Desc = FRDGBufferDesc::CreateStructuredDesc(Stride, Count);
            Pooled = AllocatePooledBuffer(Desc, Name);

            FBufferRHIRef Buf = Pooled->GetRHI();
            void* Dst = RHI.LockBuffer(Buf, 0, Stride * Count, RLM_WriteOnly);
            FMemory::Memcpy(Dst, Src, Stride * Count);
            RHI.UnlockBuffer(Buf);
        };

        Upload(Child.GetData(), sizeof(int32), Child.Num(), GPU->ChildPooled, TEXT("NeRFChild"));
        Upload(Data.GetData(),  sizeof(float),  Data.Num(),  GPU->DataPooled,  TEXT("NeRFData"));
    });

    return GPU;
}

// ---------------------------------------------------------------------------
// Per-frame render — called from NeRFViewExtension on the render thread.
// Runs a fullscreen pixel shader pass over the NeRF render target.
// SceneTexturesUB is the FSceneTextureUniformParameters UB provided by
// PostRenderBasePassDeferred_RenderThread — it carries the hardware depth
// texture bound as depth2d<float> on Metal, enabling correct depth reads.
// ---------------------------------------------------------------------------
inline void NeRF_RenderFrame(
    FRDGBuilder&          GraphBuilder,
    const FSceneView&     View,
    const FNeRFGPUData&   GPU,
    FRDGTextureRef        OutTexture,
    FRDGTextureRef        OutDepthTexture,
    float Fx, float Fy, int W, int H,
    float StepSize, float SigmaThresh, float StopThresh,
    float NeRFCmPerUnit,
    const FMatrix44f&     NeRFCamTransform)
{
    FRDGBufferRef ChildRDG = GraphBuilder.RegisterExternalBuffer(GPU.ChildPooled, TEXT("NeRFChild"));
    FRDGBufferRef DataRDG  = GraphBuilder.RegisterExternalBuffer(GPU.DataPooled,  TEXT("NeRFData"));

    FNeRFTreeConstants TC;
    TC.TreeOffset  = FVector3f(GPU.Offset[0], GPU.Offset[1], GPU.Offset[2]);
    TC.TreeScale   = FVector3f(GPU.Scale[0],  GPU.Scale[1],  GPU.Scale[2]);
    TC.N = GPU.N; TC.N3 = GPU.N3; TC.DataDim = GPU.DataDim;
    TC.BasisDim = GPU.BasisDim; TC.BasisFormat = GPU.BasisFormat;

    FNeRFCameraConstants CC;
    CC.CamFx = Fx; CC.CamFy = Fy; CC.CamWidth = W; CC.CamHeight = H;
    CC.CamTransform = NeRFCamTransform;

    FNeRFRenderOptions RO;
    RO.StepSize = StepSize; RO.SigmaThresh = SigmaThresh; RO.StopThresh = StopThresh;
    RO.Background = 0.f;
    RO.RenderBboxMin = FVector4f(0,0,0,0); RO.RenderBboxMax = FVector4f(1,1,1,0);
    RO.BasisMin = 0; RO.BasisMax = 24;
    RO.CmPerNeRFUnit = NeRFCmPerUnit;

    auto* Params = GraphBuilder.AllocParameters<FNeRFVolumeRenderPS::FParameters>();
    Params->TreeChild     = GraphBuilder.CreateSRV(FRDGBufferSRVDesc(ChildRDG));
    Params->TreeData      = GraphBuilder.CreateSRV(FRDGBufferSRVDesc(DataRDG));
    // Depth texture bound as a standalone Texture2D — no static UB slot needed.
    // Read in the shader via SampleLevel() (not Load()) for Metal compatibility.
    Params->NeRFTreeConstants   = TUniformBufferRef<FNeRFTreeConstants>  ::CreateUniformBufferImmediate(TC, UniformBuffer_SingleFrame);
    Params->NeRFCameraConstants = TUniformBufferRef<FNeRFCameraConstants>::CreateUniformBufferImmediate(CC, UniformBuffer_SingleFrame);
    Params->NeRFRenderOptions   = TUniformBufferRef<FNeRFRenderOptions>  ::CreateUniformBufferImmediate(RO, UniformBuffer_SingleFrame);
    Params->View       = View.ViewUniformBuffer;
    Params->RenderTargets[0] = FRenderTargetBinding(OutTexture,      ERenderTargetLoadAction::ENoAction);
    Params->RenderTargets[1] = FRenderTargetBinding(OutDepthTexture, ERenderTargetLoadAction::ENoAction);

    TShaderMapRef<FNeRFVolumeRenderPS> PS(GetGlobalShaderMap(View.GetFeatureLevel()));
    FPixelShaderUtils::AddFullscreenPass(
        GraphBuilder,
        GetGlobalShaderMap(View.GetFeatureLevel()),
        RDG_EVENT_NAME("NeRFVolumeRender"),
        PS,
        Params,
        FIntRect(FIntPoint::ZeroValue, FIntPoint(W, H)));
}
