#pragma once
// MetalRenderBackend.h — Metal GPU backend interface (included on all platforms).
// The implementation is in MetalRenderBackend.mm (compiled only on Apple).

#include "VolumeRenderer.h"  // for RenderBackend, RenderTarget

namespace nerf {

#ifdef NERF_USE_METAL

class MetalRenderBackend : public RenderBackend {
public:
    MetalRenderBackend();
    ~MetalRenderBackend() override;

    const char* name() const override { return "Metal"; }
    void upload(const N3Tree& tree) override;
    RenderTarget render(const Camera& cam, const RenderOptions& opt) override;

private:
    struct Impl;
    Impl* impl_;  // Pimpl to keep ObjC out of C++ headers
};

#endif // NERF_USE_METAL

} // namespace nerf
