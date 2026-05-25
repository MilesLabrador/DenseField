# DenseField Native (CPU/Metal)

Standalone C++ implementation of the volrend NeRF renderer with CPU and Metal GPU backends. Use this for:
- Offline NeRF rendering and testing
- Developing/optimizing the core renderer without UE5
- Batch processing multiple NeRF models
- Profiling and benchmarking

## Quick Start

```bash
cd native
cmake -S . -B build
make -C build
./build/NeRFVolRend  # outputs to output.ppm / output.png
```

## Requirements
- CMake 3.15+
- C++17 compiler (clang/MSVC)
- Metal SDK (macOS)
- cnpy (included as vendored code)

## Architecture

### Core Modules
- `NeRFMath.h` — Vector/matrix math, fp16↔fp32
- `N3TreeLoader.h` — Load `.npz` NeRF models
- `OctreeQuery.h` — Volumetric octree traversal
- `VolumeRenderer.h` — Ray tracing and SH evaluation
- `SHEval.h` — Spherical Harmonics basis functions
- `MetalRenderBackend.mm` — GPU acceleration (Metal)

### Build Options
Edit `CMakeLists.txt` to toggle:
- `ENABLE_METAL` — GPU rendering (default: ON for macOS)
- `ENABLE_CPU` — CPU rendering (default: ON)
- `CMAKE_BUILD_TYPE` — Debug/Release

## Configuration

In `main.cpp`, customize:
- Input model: `N3TreeLoader::Load("lego.npz")`
- Render settings: `StepSize`, `SigmaThresh`, `StopThresh`
- Camera pose and viewport

## Output

- `output.ppm` — Raw PPM image (lossless)
- `output.png` — Converted PNG (for viewing)

## Performance

- **CPU path:** Single-threaded, slow but works anywhere
- **Metal path:** 100–200M rays/sec on M1/M2 Macs

## For UE5 Integration

See [../Plugins/DenseField/](../Plugins/DenseField/) — this native code is referenced by the plugin but you don't need to compile it separately for UE5 usage.

---

**Last Updated:** May 2026
