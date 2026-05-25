#pragma once
// VolumeRenderer.h — CPU port of volrend's `trace_ray` CUDA kernel.
//
// The same algorithm is reproduced in:
//   shaders/NeRFOctreeQuery.ush + NeRFVolumeRender.usf  (HLSL — UE5)
//   shaders/NeRFVolumeRender.metal                      (MSL — Metal)
//
// References:
//   • Yu et al., "PlenOctrees for Real-time Rendering of Neural Radiance Fields"
//     https://arxiv.org/abs/2103.14024
//   • volrend: https://github.com/sxyu/volrend
//     src/cuda/volrend.cu + include/volrend/cuda/rt_core.cuh

#include "NeRFMath.h"
#include "N3TreeLoader.h"
#include "OctreeQuery.h"
#include "SHEval.h"
#include "Camera.h"
#include <cmath>
#include <thread>
#include <vector>

namespace nerf {

// ---------------------------------------------------------------------------
// Render options — mirrors volrend::RenderOptions
// ---------------------------------------------------------------------------
struct RenderOptions {
    float step_size         = 1e-4f;
    float sigma_thresh      = 1e-2f;   // skip voxels below this sigma
    float stop_thresh       = 1e-2f;   // early-exit when transmittance < this
    float background        = 1.f;     // background brightness [0,1]
    float render_bbox[6]    = {0,0,0,1,1,1};  // AABB in [0,1]^3 (normalised)
    int   basis_min         = 0;
    int   basis_max         = 24;      // inclusive
};

// ---------------------------------------------------------------------------
// DDA helpers — compute ray/box intersection intervals
// ---------------------------------------------------------------------------
inline void dda_world(const float cen[3], const float invdir[3],
                      const float bbox[6],
                      float& tmin, float& tmax) {
    tmin = 0.f; tmax = 1e4f;
    for (int i = 0; i < 3; ++i) {
        float t1 = (bbox[i]     + 1e-6f - cen[i]) * invdir[i];
        float t2 = (bbox[i + 3] - 1e-6f - cen[i]) * invdir[i];
        tmin = std::max(tmin, std::min(t1, t2));
        tmax = std::min(tmax, std::max(t1, t2));
    }
}

// Distance to exit the unit cell from fractional position `pos` along `invdir`.
inline float dda_unit(const float pos[3], const float invdir[3]) {
    float tmax = 1e4f;
    for (int i = 0; i < 3; ++i) {
        float t1 = -pos[i] * invdir[i];
        float t2 =  t1 + invdir[i];
        tmax = std::min(tmax, std::max(t1, t2));
    }
    return tmax;
}

// ---------------------------------------------------------------------------
// trace_ray — primary rendering function (one ray → RGBA pixel)
// ---------------------------------------------------------------------------
// `dir_world`  — normalised ray direction in world space (used for SH eval)
// `cen_world`  — ray origin (camera position) in world space
// Returns float4(R, G, B, alpha).
inline float4 trace_ray(
        const N3Tree&      tree,
        float3             dir_world,   // view direction for SH
        float3             cen_world,   // ray origin
        const RenderOptions& opt)
{
    // ------------------------------------------------------------------
    // Transform ray into the tree's normalised [0,1]^3 coordinate frame
    // ------------------------------------------------------------------
    float dir[3]  = { dir_world.x  * tree.scale[0],
                      dir_world.y  * tree.scale[1],
                      dir_world.z  * tree.scale[2] };

    // delta_scale compensates for the non-uniform scaling applied to dir
    float delta_scale = 1.f / std::sqrt(dir[0]*dir[0] + dir[1]*dir[1] + dir[2]*dir[2]);
    dir[0] *= delta_scale;
    dir[1] *= delta_scale;
    dir[2] *= delta_scale;

    float cen[3] = {
        tree.offset[0] + tree.scale[0] * cen_world.x,
        tree.offset[1] + tree.scale[1] * cen_world.y,
        tree.offset[2] + tree.scale[2] * cen_world.z
    };

    float invdir[3] = {
        1.f / (dir[0] + 1e-9f),
        1.f / (dir[1] + 1e-9f),
        1.f / (dir[2] + 1e-9f)
    };

    // ------------------------------------------------------------------
    // AABB entry / exit
    // ------------------------------------------------------------------
    float tmin, tmax;
    dda_world(cen, invdir, opt.render_bbox, tmin, tmax);

    if (tmax < 0.f || tmin > tmax)
        return { opt.background, opt.background, opt.background, 0.f };

    // ------------------------------------------------------------------
    // Pre-compute SH basis for the view direction
    // ------------------------------------------------------------------
    const int basis_dim = tree.data_format.basis_dim;
    float basis[25] = {};
    if (tree.data_format.format == BasisFormat::SH && basis_dim > 0) {
        eval_sh_basis(normalize(dir_world), basis_dim, basis);
        // Clamp to the requested band range
        for (int i = 0; i < opt.basis_min;   ++i) basis[i] = 0.f;
        for (int i = opt.basis_max + 1; i < basis_dim; ++i) basis[i] = 0.f;
    }

    // ------------------------------------------------------------------
    // Ray march
    // ------------------------------------------------------------------
    float  light_intensity = 1.f;
    float3 color(0.f);
    float  t = tmin;

    while (t < tmax) {
        float pos[3] = {
            cen[0] + t * dir[0],
            cen[1] + t * dir[1],
            cen[2] + t * dir[2]
        };

        float       cube_sz  = 1.f;
        const float* node_val = query_single_from_root(tree, pos, &cube_sz);

        // Step size = time to exit current voxel + epsilon
        const float t_subcube = dda_unit(pos, invdir) / cube_sz;
        const float delta_t   = t_subcube + opt.step_size;

        // Sigma is stored in the last channel
        const float sigma = node_val[tree.data_dim - 1];

        if (sigma > opt.sigma_thresh) {
            // Transmittance weight for this sample
            const float att    = std::exp(-delta_t * delta_scale * sigma);
            const float weight = light_intensity * (1.f - att);

            // Evaluate colour
            float3 sample_rgb;
            if (tree.data_format.format == BasisFormat::SH && basis_dim > 0) {
                sample_rgb = eval_sh_color(node_val, basis_dim, basis);
            } else {
                // RGBA: first 3 channels are linear RGB
                sample_rgb = { node_val[0], node_val[1], node_val[2] };
            }

            color += sample_rgb * weight;
            light_intensity *= att;

            // Early exit: almost fully opaque
            if (light_intensity < opt.stop_thresh) {
                float scale = 1.f / (1.f - light_intensity);
                color *= scale;
                return float4(color, 1.f);
            }
        }

        t += delta_t;
    }

    // Composite over background
    const float alpha  = 1.f - light_intensity;
    const float remain = opt.background * light_intensity;
    return float4(
        color.x + remain,
        color.y + remain,
        color.z + remain,
        alpha
    );
}

// ---------------------------------------------------------------------------
// RenderBackend — abstract interface so Metal / UE5 backends slot in cleanly
// ---------------------------------------------------------------------------
struct RenderTarget {
    std::vector<uint8_t> pixels; // RGBA8, width*height*4 bytes
    int width, height;
};

class RenderBackend {
public:
    virtual ~RenderBackend() = default;
    virtual const char* name() const = 0;
    // Upload tree data to the backend (call once after loading).
    virtual void upload(const N3Tree& tree) = 0;
    // Render one frame.
    virtual RenderTarget render(const Camera& cam, const RenderOptions& opt) = 0;
};

// ---------------------------------------------------------------------------
// CPURenderBackend — multithreaded CPU implementation
// ---------------------------------------------------------------------------

class CPURenderBackend : public RenderBackend {
public:
    const char* name() const override { return "CPU"; }

    void upload(const N3Tree& tree) override { tree_ = &tree; }

    RenderTarget render(const Camera& cam, const RenderOptions& opt) override {
        RenderTarget rt;
        rt.width  = cam.width;
        rt.height = cam.height;
        rt.pixels.resize((size_t)cam.width * cam.height * 4);

        const int total   = cam.width * cam.height;
        const int n_cores = std::max(1u, std::thread::hardware_concurrency());
        const int chunk   = (total + n_cores - 1) / n_cores;

        std::vector<std::thread> threads;
        threads.reserve(n_cores);

        for (int t = 0; t < n_cores; ++t) {
            int start = t * chunk;
            int end   = std::min(start + chunk, total);
            threads.emplace_back([&, start, end]() {
                for (int idx = start; idx < end; ++idx) {
                    int px = idx % cam.width;
                    int py = idx / cam.width;

                    Ray    ray  = make_ray(cam, px, py);
                    float4 rgba = trace_ray(*tree_, ray.dir, ray.origin, opt);

                    uint8_t* p = &rt.pixels[idx * 4];
                    p[0] = static_cast<uint8_t>(std::min(rgba.x, 1.f) * 255.f);
                    p[1] = static_cast<uint8_t>(std::min(rgba.y, 1.f) * 255.f);
                    p[2] = static_cast<uint8_t>(std::min(rgba.z, 1.f) * 255.f);
                    p[3] = static_cast<uint8_t>(std::min(rgba.w, 1.f) * 255.f);
                }
            });
        }
        for (auto& th : threads) th.join();
        return rt;
    }

private:
    const N3Tree* tree_ = nullptr;
};

} // namespace nerf
