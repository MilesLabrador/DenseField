#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "NeRFRenderComponent.generated.h"

class FNeRFViewExtension;
struct FNeRFGPUData;

UCLASS(ClassGroup=Rendering, meta=(BlueprintSpawnableComponent),
       DisplayName="NeRF Volume Renderer")
class NERFVOLREND_API UNeRFRenderComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UNeRFRenderComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF")
    FString NpzFilePath;

    /** RGBA16F render target — assign in Details, reference in M_NeRFComposite */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF")
    TObjectPtr<UTextureRenderTarget2D> NeRFRenderTarget;

    /** R32F depth render target — first-hit world distance (cm) for occlusion test in M_NeRFComposite */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF")
    TObjectPtr<UTextureRenderTarget2D> NeRFDepthRenderTarget;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF")
    bool bLoadOnBeginPlay = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF")
    bool bAutoRender = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF|Quality",
              meta=(ClampMin="0.00001", ClampMax="0.01"))
    float StepSize = 1e-4f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF|Quality",
              meta=(ClampMin="0.0", ClampMax="1.0"))
    float SigmaThreshold = 0.01f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF|Quality",
              meta=(ClampMin="0.0", ClampMax="1.0"))
    float StopThreshold = 0.01f;

    /**
     * World-space position of the NeRF scene origin (UE5 cm).
     * Place the actor containing this component where you want the NeRF to appear,
     * then set this to match the actor's world location, or leave at (0,0,0) if the
     * actor is at the origin.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF|Transform")
    FVector NeRFOriginInWorld = FVector(0.f, 0.f, 0.f);

    /**
     * How many UE5 centimetres equal one NeRF world unit.
     * For the lego.npz PlenOctree (radius ~4 units, scene ~2 units wide)
     * a value of 100 means 1 NeRF unit = 1 metre = 100 cm.
     * Place the UE5 camera ~400 cm from NeRFOriginInWorld to match the
     * reference viewpoint used to train the lego scene.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF|Transform",
              meta=(ClampMin="1.0"))
    float CmPerNeRFUnit = 100.f;

    UFUNCTION(BlueprintCallable, Category="NeRF")
    void LoadTree();

    UFUNCTION(BlueprintCallable, Category="NeRF")
    void RenderFrame();

    UFUNCTION(BlueprintPure, Category="NeRF")
    bool IsTreeLoaded() const { return bTreeLoaded; }

    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type Reason) override;
    void TickComponent(float DeltaTime, ELevelTick TickType,
                       FActorComponentTickFunction* Func) override;

private:
    TSharedPtr<FNeRFGPUData, ESPMode::ThreadSafe> GPUData;
    TSharedPtr<FNeRFViewExtension, ESPMode::ThreadSafe> ViewExtension;
    bool bTreeLoaded = false;
};
