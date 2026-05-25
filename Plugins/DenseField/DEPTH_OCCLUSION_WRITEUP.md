# NeRF Depth Occlusion in UE5 on Metal — Writeup

## Goal

Make a custom plugin pixel shader (NeRF volume ray-marcher writing to a render
target) be **occluded by ordinary scene geometry** so the lego bulldozer NeRF
gets hidden behind a wall instead of always rendering on top.

---

## What we tried first (and why it failed)

### Attempt 1 — read SceneDepth inside the NeRF shader

The "obvious" approach: have the pixel shader sample `SceneDepth` per-pixel,
convert to linear cm, clamp the ray-march `t_max`, and let the volume integrator
return alpha=0 where the wall is closer than the first sample.

We bound the depth texture as a standalone RDG parameter:

```cpp
SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneDepth)
```

```hlsl
Texture2D SceneDepth;
float d = SceneDepth.SampleLevel(GlobalPointClampedSampler, uv, 0).r;
```

This is the same pattern DiaphragmDOF uses (`DOFSetup.usf:267`). Supposedly the
"proven" cross-platform approach.

**Result on Metal:** `d` was always 0 — the sampler silently returned a
constant. We tried every variant:

- `Texture2D` vs `Texture2D<float>` (the cross-compiler picks
  `texture2d<float>` for the latter, which is incompatible with hardware
  depth-format textures on Metal).
- `SampleLevel` vs `Load` (Load → `texture2d<float>.read()` in MSL, also broken
  for depth formats).
- Two different view-extension hooks: `PostRenderBasePassDeferred_RenderThread`
  and `PrePostProcessPass_RenderThread`. Neither produced a real depth value.

  We confirmed the shader pass was actually running by overriding `MainPS` to
  return solid magenta — the screen filled with magenta, so the binding for
  `SceneDepth` itself was the problem, not the pass.

### Why it failed (best theory)

`FSceneTextureUniformParameters::SceneDepthTexture` returns the engine's
hardware depth target. On Metal, that's a depth-format texture
(`MTLPixelFormatDepth32Float` or similar) which can only be sampled as
`depth2d<float>` in MSL — not as `texture2d<float>`. UE5 normally handles this
correctly when the binding goes through the static `SceneTextures` uniform
buffer, where the engine has special-cased the type. When you bind it as a
plain `SHADER_PARAMETER_RDG_TEXTURE` from a plugin pass, the cross-compiler has
no metadata to tell it the texture is a depth format, and emits a regular
color sampler call. The Metal driver silently returns 0 instead of erroring.

The DiaphragmDOF case works because it's an engine pass with engine-side
shader compilation hooks. Plugin RDG passes don't get the same treatment, at
least not reliably.

---

## The approach that worked

**Stop reading scene depth from inside the shader entirely.** Instead:

1. **Have the NeRF shader emit its own depth** (the world-space distance to the
   first volumetric "hit") to a **second render target**.
2. **Do the depth comparison in the post-process material**, where
   `SceneTexture:SceneDepth` is the engine's first-class, platform-tested path
   for sampling scene depth.

   The post-process material is plain UE5 plumbing — every UE5 user's depth-of-
   field, fog, outline material uses `SceneTexture:SceneDepth` and it works on
   every platform without tricks.

### Architecture

```
                 ┌──────────────────────┐
                 │  NeRFVolumeRender PS │
                 │  (ray-march octree)  │
                 └──────────┬───────────┘
                            │
              SV_Target0 ───┤───── SV_Target1
                            │
                ┌───────────▼────────┐  ┌────────▼─────────┐
                │ RT_NeRF (RGBA16F)  │  │ RT_NeRFDepth     │
                │ premultiplied rgb+a│  │ R32F: cm to first│
                └────────────────────┘  │ NeRF "hit"       │
                            │           └────────┬─────────┘
                            │                    │
                            ▼                    ▼
                ┌──────────────────────────────────────────┐
                │       M_NeRFComposite (post-process)     │
                │                                          │
                │  SceneTexture:SceneDepth ──────┐         │
                │  RT_NeRFDepth.r ───────────────┤         │
                │                                ▼         │
                │              If(scene >= nerf, 1, 0)     │
                │                          │               │
                │  RT_NeRF.a ─── × ────────┘               │
                │                │                         │
                │                ▼                         │
                │      Lerp(SceneColor, RT_NeRF.rgb, gate) │
                │                │                         │
                │                ▼                         │
                │           Emissive Color                 │
                └──────────────────────────────────────────┘
```

### Pieces

**Shader (`NeRFVolumeRender.usf`)**

```hlsl
void MainPS(
    float4 SvPos      : SV_Position,
    out float4 OutColor   : SV_Target0,
    out float  OutDepthCm : SV_Target1)
{
    // ... ray setup ...
    float first_hit_world = 1e9;        // NeRF units along the ray
    float4 rgba = TraceRay(ray_dir, ray_origin, 1e9, first_hit_world);

    // Convert NeRF-units along-ray distance → linear camera-space cm.
    // SceneTexture:SceneDepth in materials returns linear cm; matching that
    // lets us compare without any extra material math.
    float cos_theta      = -ray_dir_cam.z / length(ray_dir_cam);
    float linear_cm      = first_hit_world * CmPerNeRFUnit * cos_theta;

    OutColor   = float4(rgba.rgb * rgba.a, rgba.a);
    OutDepthCm = (first_hit_world > 1e8) ? 1e9 : linear_cm;
}
```

`TraceRay` was modified to track the first sample where sigma exceeded the
threshold and write the corresponding internal `t` (converted to NeRF world
units) into `OutFirstHitWorld`.

**C++ shader struct (`NeRFShaders.h`)**

`RENDER_TARGET_BINDING_SLOTS()` already supports MRT — just bind both:

```cpp
Params->RenderTargets[0] = FRenderTargetBinding(OutTexture,      ENoAction);
Params->RenderTargets[1] = FRenderTargetBinding(OutDepthTexture, ENoAction);
```

**Component property (`NeRFRenderComponent.h`)**

```cpp
UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NeRF")
TObjectPtr<UTextureRenderTarget2D> NeRFDepthRenderTarget;
```

The user creates an `RT_NeRFDepth` asset (RenderTargetFormat = `RTF_R32f`,
matching size to `RT_NeRF`) and assigns it.

**View extension** resolves both render targets on the render thread,
registers them with RDG, and passes both to `NeRF_RenderFrame`. No depth
texture is read from the scene at all.

**Material (`M_NeRFComposite`)**

Nodes:
- `SceneTexture:PostProcessInput0` → ComponentMask(RGB) → `Lerp.A`
- `Texture Sample` (RT_NeRF) → RGB → `Lerp.B`
- `Texture Sample` (RT_NeRFDepth) → R → `If.B` (NeRFDepthCm)
- `SceneTexture:SceneDepth` → ComponentMask(R) → `If.A` (SceneDepthCm)
- `If` (A>B → 1, A<B → 0, A==B → 0) → `Multiply.A`
- `Texture Sample` (RT_NeRF).A → `Multiply.B`
- `Multiply` output → `Lerp.Alpha`
- `Lerp` output → `Emissive Color`

When the scene is closer than the NeRF first hit, the gate is 0, the lerp
factor becomes 0, and the scene shows through. When the NeRF is closer, the
gate is 1 and the NeRF's own alpha controls compositing as before.

---

## Concepts and gotchas worth remembering

### Reversed-Z and `ConvertFromDeviceZ`
UE5 uses reversed-Z: hardware depth `0 = far plane`, `1 = near plane`. The
helper `ConvertFromDeviceZ` (in `Common.ush`) handles the conversion to
linear view-space cm using `View.InvDeviceZToWorldZTransform`. We don't need
this anymore in the new design because we never look at hardware depth in HLSL.

### Premultiplied alpha
The NeRF compositor uses premultiplied alpha. The shader writes
`(rgb * a, a)` to the color RT, and the post-process material's `Lerp` blends
the premultiplied color over the scene. With premultiplied alpha, "fully
transparent" is `(0, 0, 0, 0)`, not `(anything, 0)`.

### Lerp type rules in the material editor
A `Lerp` (LinearInterpolate) requires matching dimensions on A and B. If you
plug a float4 into B and a float3 into A, the material fails to compile, falls
back to the default post-process material, and your render breaks completely
silently (the Output Log shows the error). Always go through ComponentMask or
the typed RGB pin on a Texture Sample.

### Live Coding can't add new UPROPERTYs
Live Coding only patches function bodies. Adding a new reflected property
(`UPROPERTY`, new `UCLASS`, etc.) requires a real rebuild. Easiest way:

1. Close the editor.
2. Delete `Binaries/` and `Intermediate/` in both the project root and the
   plugin folder.
3. Double-click the `.uproject` — UE detects missing modules and prompts
   "Rebuild now?". Click Yes.

   Don't try to build from Xcode unless you really need to — `Generate Project
   Files` produces a workspace with a stub `UnrealGame` target that doesn't know
   about your project's signing/Info.plist setup.

### Render-thread vs game-thread resource access
Game thread sets `ViewExtension->RTResource =
NeRFRenderTarget->GameThread_GetRenderTargetResource()`. The render thread
later calls `RTResource->GetRenderTargetTexture()` inside the view extension
hook. Both halves are necessary — the game thread gets the resource pointer,
but the actual `FRHITexture` must only be touched on the render thread.

### Why we use a second render target instead of packing depth into alpha
We need premultiplied RGB+A for the color compositing. There's no spare
channel in `RT_NeRF` to also carry depth. Two RTs cost almost nothing — one
extra binding, one extra `SV_Target` declaration in the shader, and the
hardware writes both in the same fragment invocation.

### `If` node trick for binary visibility
The material editor doesn't have a literal "depth test" node. The `If` node
serves the same purpose: A < B → 0, A > B → 1, A == B → 0 (or 1, doesn't
matter for the wall case). Multiply against the existing alpha to combine
with the NeRF's own opacity.

### `View.BufferSizeAndInvSize` vs `ResolvedView.ViewSizeAndInvSize`
Buffer size is the allocated texture size; view size is the active sub-rect
inside it (e.g. for split-screen). For sampling scene textures from a
fullscreen plugin pass you generally want the buffer-space UV computed via
`(texel + 0.5) * BufferSizeAndInvSize.zw`. This is moot in the final design
since we don't sample scene textures in HLSL anymore, but it's the rule.

---

## Net result

Bulldozer is properly hidden by walls. The depth gate runs in the material at
~free cost (one If node and a multiply). The NeRF shader stayed simple and is
now portable to any backend that supports MRT — no platform-specific depth-
binding hacks anywhere in the plugin.

