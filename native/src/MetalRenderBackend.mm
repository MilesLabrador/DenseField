// MetalRenderBackend.mm — Objective-C++ Metal GPU backend.
//
// Dispatch map to the HLSL/CPU algorithm:
//   TreeChild buffer      ← N3Tree::child  (int32)
//   TreeData  buffer      ← N3Tree::data   (float32, fp16→fp32 already done)
//   Tree/Camera/Options   ← constant buffers (indices 2, 3, 4)
//   OutTexture            ← MTLTexture RGBA32Float → readback to CPU bytes

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include "MetalRenderBackend.h"
#include "N3TreeLoader.h"
#include "Camera.h"
#include "VolumeRenderer.h"

#include <stdexcept>
#include <cstring>
#include <cstdio>

namespace nerf {

// ---------------------------------------------------------------------------
// Constant buffer layouts — must match NeRFVolumeRender.metal exactly
// ---------------------------------------------------------------------------
struct MTLTreeConstants {
    float offset[3];  float _p0;
    float scale[3];   float _p1;
    int   N, N3, data_dim, basis_dim, basis_format;
    float _p2[3];
};

struct MTLCameraConstants {
    float fx, fy;
    int   width, height;
    float transform[12];
};

struct MTLRenderOptions {
    float step_size, sigma_thresh, stop_thresh, background;
    float bbox_min[4];
    float bbox_max[4];
    int   basis_min, basis_max;
    float _p[2];
};

// ---------------------------------------------------------------------------
// Pimpl
// ---------------------------------------------------------------------------
struct MetalRenderBackend::Impl {
    id<MTLDevice>              device;
    id<MTLCommandQueue>        queue;
    id<MTLComputePipelineState> pipeline;

    id<MTLBuffer> child_buf;   // GPU copy of tree.child
    id<MTLBuffer> data_buf;    // GPU copy of tree.data

    MTLTreeConstants   tc  = {};
    int                tree_capacity = 0;

    void init() {
        device = MTLCreateSystemDefaultDevice();
        if (!device) throw std::runtime_error("No Metal device found");

        queue = [device newCommandQueue];

        // Load pre-compiled metallib (path injected by CMake as NERF_METAL_LIB_PATH)
        NSError* err = nil;
        NSString* lib_path = @NERF_METAL_LIB_PATH;
        id<MTLLibrary> lib = [device newLibraryWithFile:lib_path error:&err];
        if (!lib) {
            fprintf(stderr, "[Metal] Could not load metallib: %s\n",
                    [[err localizedDescription] UTF8String]);
            throw std::runtime_error("Failed to load Metal library");
        }

        id<MTLFunction> fn = [lib newFunctionWithName:@"nerf_render"];
        if (!fn) throw std::runtime_error("Kernel 'nerf_render' not found");

        pipeline = [device newComputePipelineStateWithFunction:fn error:&err];
        if (!pipeline) {
            fprintf(stderr, "[Metal] Pipeline error: %s\n",
                    [[err localizedDescription] UTF8String]);
            throw std::runtime_error("Failed to create Metal pipeline");
        }

        fprintf(stderr, "[Metal] Initialised on: %s\n",
                [[device name] UTF8String]);
    }
};

// ---------------------------------------------------------------------------
MetalRenderBackend::MetalRenderBackend() : impl_(new Impl) { impl_->init(); }
MetalRenderBackend::~MetalRenderBackend() { delete impl_; }

// ---------------------------------------------------------------------------
void MetalRenderBackend::upload(const N3Tree& tree) {
    // Child buffer
    size_t child_bytes = tree.child.size() * sizeof(int32_t);
    impl_->child_buf = [impl_->device newBufferWithBytes:tree.child.data()
                                                   length:child_bytes
                                                  options:MTLResourceStorageModeShared];
    // Data buffer
    size_t data_bytes = tree.data.size() * sizeof(float);
    impl_->data_buf  = [impl_->device newBufferWithBytes:tree.data.data()
                                                   length:data_bytes
                                                  options:MTLResourceStorageModeShared];
    // TreeConstants
    auto& tc    = impl_->tc;
    tc.offset[0] = tree.offset[0]; tc.offset[1] = tree.offset[1]; tc.offset[2] = tree.offset[2];
    tc.scale[0]  = tree.scale[0];  tc.scale[1]  = tree.scale[1];  tc.scale[2]  = tree.scale[2];
    tc.N         = tree.N;
    tc.N3        = tree.N3;
    tc.data_dim  = tree.data_dim;
    tc.basis_dim = tree.data_format.basis_dim;
    tc.basis_format = (tree.data_format.format == BasisFormat::SH) ? 1 : 0;

    impl_->tree_capacity = tree.capacity;
    fprintf(stderr, "[Metal] Uploaded %zu child ints, %zu data floats\n",
            tree.child.size(), tree.data.size());
}

// ---------------------------------------------------------------------------
RenderTarget MetalRenderBackend::render(const Camera& cam, const RenderOptions& opt) {
    const int W = cam.width, H = cam.height;

    // --- Output texture ---
    MTLTextureDescriptor* td = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float
                                     width:W height:H mipmapped:NO];
    td.usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead;
    id<MTLTexture> out_tex = [impl_->device newTextureWithDescriptor:td];

    // --- Camera constants ---
    MTLCameraConstants cc = {};
    cc.fx = cam.fx; cc.fy = cam.fy;
    cc.width = W;   cc.height = H;
    std::memcpy(cc.transform, cam.transform, sizeof(cam.transform));

    // --- Render options ---
    MTLRenderOptions ro = {};
    ro.step_size    = opt.step_size;
    ro.sigma_thresh = opt.sigma_thresh;
    ro.stop_thresh  = opt.stop_thresh;
    ro.background   = opt.background;
    ro.bbox_min[0] = opt.render_bbox[0]; ro.bbox_min[1] = opt.render_bbox[1];
    ro.bbox_min[2] = opt.render_bbox[2]; ro.bbox_min[3] = 0.f;
    ro.bbox_max[0] = opt.render_bbox[3]; ro.bbox_max[1] = opt.render_bbox[4];
    ro.bbox_max[2] = opt.render_bbox[5]; ro.bbox_max[3] = 0.f;
    ro.basis_min   = opt.basis_min;
    ro.basis_max   = opt.basis_max;

    // --- Command buffer ---
    id<MTLCommandBuffer> cmd  = [impl_->queue commandBuffer];
    id<MTLComputeCommandEncoder> enc = [cmd computeCommandEncoder];
    [enc setComputePipelineState:impl_->pipeline];

    [enc setBuffer:impl_->child_buf offset:0 atIndex:0];
    [enc setBuffer:impl_->data_buf  offset:0 atIndex:1];
    [enc setBytes:&impl_->tc        length:sizeof(impl_->tc) atIndex:2];
    [enc setBytes:&cc               length:sizeof(cc)        atIndex:3];
    [enc setBytes:&ro               length:sizeof(ro)        atIndex:4];
    [enc setTexture:out_tex          atIndex:0];

    // Dispatch: 8×8 thread groups
    MTLSize tg   = { 8, 8, 1 };
    MTLSize grid = { (NSUInteger)((W + 7) / 8), (NSUInteger)((H + 7) / 8), 1 };
    [enc dispatchThreadgroups:grid threadsPerThreadgroup:tg];
    [enc endEncoding];

    [cmd commit];
    [cmd waitUntilCompleted];

    // --- Readback RGBA32Float → RGBA8 ---
    RenderTarget rt;
    rt.width  = W;
    rt.height = H;
    rt.pixels.resize((size_t)W * H * 4);

    std::vector<float> floatbuf((size_t)W * H * 4);
    [out_tex getBytes:floatbuf.data()
          bytesPerRow:W * 4 * sizeof(float)
           fromRegion:MTLRegionMake2D(0, 0, W, H)
         mipmapLevel:0];

    for (int i = 0; i < W * H * 4; ++i)
        rt.pixels[i] = static_cast<uint8_t>(
            std::min(std::max(floatbuf[i], 0.f), 1.f) * 255.f);

    return rt;
}

} // namespace nerf
