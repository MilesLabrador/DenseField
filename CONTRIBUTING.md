# DenseField Code Standards & Architecture

This document outlines the coding standards and architectural patterns used throughout DenseField. If you'd like to contribute or adapt the code for your own work, these are the conventions to follow.

## Code Style

### C++ (Plugin and Native)

Follow Unreal Engine coding standards:
- **Naming:** `FClassName`, `VariableName`, `GetterMethodName()`, `Local variable_name`
- **Headers:** Use `#pragma once` (not include guards)
- **Comments:** Only when "why" is non-obvious; avoid redundant comments
- **Const correctness:** Use `const` liberally for safety
- **nullptr:** Use `nullptr`, not `NULL` or `0`

Example:
```cpp
// In header
class FNeRFComponent : public UActorComponent
{
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NeRF")
    float CmPerNeRFUnit = 100.f;
    
    void RenderFrame(class FRDGBuilder& GraphBuilder);
    
private:
    float GetVolumeOpacity() const;
};

// In implementation
void FNeRFComponent::RenderFrame(FRDGBuilder& GraphBuilder)
{
    // Implementation
}
```

### HLSL Shaders

- Use PascalCase for `cbuffer` structs and functions
- Prefix input structs with `F` (e.g., `FNeRFRenderParams`)
- Document ray march algorithm and SH evaluation clearly

### Python (Native tools/scripts)

- Use PEP 8 style
- Type hints where helpful
- Docstrings for public functions

## Development Workflow Reference

If you fork and extend this project, here are the patterns used:

### Git Commits
- **Atomic commits:** Each commit is a logical unit
- **Clear messages:** 
  - First line: 50 chars, imperative mood
  - Blank line if needed for detailed description
  
Example:
```
Fix Metal depth texture binding in NeRF shader

Previously, Texture2D<float> returned a constant value on Metal.
Changed to Texture2D with explicit pixel format specification.
```

### Testing Approach
When modifying code:
- [ ] Compiles without warnings: `Build.sh` completes successfully
- [ ] Plugin loads: No startup errors in UE5 editor
- [ ] Test level works: NeRF renders correctly with correct occlusion
- [ ] No regressions: Other UE5 features still function

### Performance Optimization
When optimizing:
- Profile with `Stat rendering`, `Stat scenerendering` in UE5
- Measure impact on GPU time (Metal pipeline)
- Document performance tradeoffs in code comments

## Architecture Notes

### Coordinate System Transformation
A key architectural detail: UE5 and NeRF use different axis conventions:
- **UE5:** x-forward, y-right, z-up
- **NeRF:** x-right, y-forward, z-up

Transformation happens in `NeRFViewExtension.cpp` before rendering.

### Metal Depth Occlusion Strategy
Reading `SceneDepth` in Metal plugin shaders causes issues. Instead:
1. NeRF renderer outputs to separate depth RT
2. Post-process material (M_NeRFComposite) compares depths
3. No shader workarounds needed

See [DEPTH_OCCLUSION_WRITEUP.md](Plugins/DenseField/DEPTH_OCCLUSION_WRITEUP.md) for details.

### Code Organization
- Plugin source in `Plugins/DenseField/Source/` follows UE5 module conventions
- Native renderer in `native/src/` is dependency-light (only cnpy + half.hpp)
- Shaders split between HLSL (UE5) and GLSL/Metal (native) with shared logic

## For Questions or Adaptation Ideas

Feel free to reference this project:
- Architecture is documented in code comments
- Key algorithms in header files (OctreeQuery.h, VolumeRenderer.h)
- See [SETUP.md](../SETUP.md) for integration patterns

Contact: mileslabrador@latemirage.com

---

Thank you for helping make DenseField better! 🚀
