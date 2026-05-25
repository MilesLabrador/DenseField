// main.cpp — NeRF POC entry point
//
// Usage:
//   ./nerf_poc [path/to/lego.npz] [output.ppm] [backend]
//
//   backend: "cpu" (default) | "metal" (macOS only)
//
// Renders a single 800×800 frame at a fixed viewpoint and writes a PPM image.
// The lego.npz must be a volrend-format PlenOctree (SH degree 2, N=2).

#include "NeRFMath.h"
#include "N3TreeLoader.h"
#include "Camera.h"
#include "VolumeRenderer.h"

#ifdef NERF_USE_METAL
#include "MetalRenderBackend.h"
#endif

#include <cstdio>
#include <cstring>
#include <string>
#include <chrono>
#include <fstream>

// ---------------------------------------------------------------------------
// PPM writer (P6 binary, no extra dependencies)
// ---------------------------------------------------------------------------
static void write_ppm(const std::string& path, const nerf::RenderTarget& rt) {
    std::ofstream f(path, std::ios::binary);
    f << "P6\n" << rt.width << " " << rt.height << "\n255\n";
    for (int i = 0; i < rt.width * rt.height; ++i) {
        // PPM is RGB, drop alpha
        f.write(reinterpret_cast<const char*>(&rt.pixels[i * 4]), 3);
    }
    fprintf(stderr, "[main] wrote %s (%dx%d)\n", path.c_str(), rt.width, rt.height);
}

int main(int argc, char** argv) {
    const char* npz_path    = (argc > 1) ? argv[1] : "lego.npz";
    const char* output_path = (argc > 2) ? argv[2] : "output.ppm";
    const char* backend_str = (argc > 3) ? argv[3] : "cpu";

    // ------------------------------------------------------------------
    // Load tree
    // ------------------------------------------------------------------
    fprintf(stderr, "[main] Loading %s ...\n", npz_path);
    nerf::N3Tree tree = nerf::load_n3tree(npz_path);

    // ------------------------------------------------------------------
    // Camera — reproduces the lego test viewpoint from the NeRF paper
    // (~45° elevation, 45° azimuth, radius ≈ 4)
    // ------------------------------------------------------------------
    const float r    = 4.f;
    const float az   = 0.785398f;   // 45° in radians
    const float el   = 0.523599f;   // 30° in radians

    nerf::float3 eye = {
        r * std::cos(el) * std::sin(az),
        r * std::cos(el) * std::cos(az),
        r * std::sin(el)
    };
    nerf::float3 target    = {0.f, 0.f, 0.f};
    nerf::float3 world_up  = {0.f, 0.f, 1.f};

    nerf::Camera cam = nerf::Camera::look_at(eye, target, world_up,
                                              800, 800, 1111.11f);

    // ------------------------------------------------------------------
    // Render options (defaults match volrend)
    // ------------------------------------------------------------------
    nerf::RenderOptions opt;
    opt.sigma_thresh = 1e-2f;
    opt.stop_thresh  = 1e-2f;
    opt.background   = 1.f;

    // ------------------------------------------------------------------
    // Select backend
    // ------------------------------------------------------------------
    std::unique_ptr<nerf::RenderBackend> backend;

    if (std::strcmp(backend_str, "metal") == 0) {
#ifdef NERF_USE_METAL
        backend = std::make_unique<nerf::MetalRenderBackend>();
        fprintf(stderr, "[main] Using Metal backend\n");
#else
        fprintf(stderr, "[main] Metal backend not compiled; falling back to CPU\n");
        backend = std::make_unique<nerf::CPURenderBackend>();
#endif
    } else {
        backend = std::make_unique<nerf::CPURenderBackend>();
        fprintf(stderr, "[main] Using CPU backend\n");
    }

    backend->upload(tree);

    // ------------------------------------------------------------------
    // Render
    // ------------------------------------------------------------------
    fprintf(stderr, "[main] Rendering %dx%d with backend '%s' ...\n",
            cam.width, cam.height, backend->name());

    auto t0 = std::chrono::high_resolution_clock::now();
    nerf::RenderTarget rt = backend->render(cam, opt);
    auto t1 = std::chrono::high_resolution_clock::now();

    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    fprintf(stderr, "[main] Render time: %.1f ms\n", ms);

    // ------------------------------------------------------------------
    // Output
    // ------------------------------------------------------------------
    write_ppm(output_path, rt);
    return 0;
}
