// NeRFVolumeRender.metal — Metal compute shader for macOS / Apple Silicon.
//
// Algorithm is identical to VolumeRenderer.h (CPU) and NeRFVolumeRender.usf (UE5).
// One thread = one pixel.
//
// Build:
//   xcrun -sdk macosx metal  -c NeRFVolumeRender.metal -o NeRFVolumeRender.air
//   xcrun -sdk macosx metallib NeRFVolumeRender.air    -o NeRFVolumeRender.metallib
// (CMakeLists.txt does this automatically.)

#include <metal_stdlib>
using namespace metal;

// ---------------------------------------------------------------------------
// Constant buffers (bound at index 0, 1, 2 from MetalRenderBackend.mm)
// ---------------------------------------------------------------------------
struct TreeConstants {
    float3 offset;
    float  _pad0;
    float3 scale;
    float  _pad1;
    int    N;
    int    N3;
    int    data_dim;
    int    basis_dim;
    int    basis_format;   // 0=RGBA 1=SH
    float3 _pad2;
};

struct CameraConstants {
    float   fx, fy;
    int     width, height;
    // 4x3 C2W stored row-major as 12 floats: right(0-2),up(3-5),back(6-8),origin(9-11)
    float   transform[12];
};

struct RenderOptions {
    float step_size;
    float sigma_thresh;
    float stop_thresh;
    float background;
    float4 bbox_min;
    float4 bbox_max;
    int    basis_min;
    int    basis_max;
    float2 _pad;
};

// ---------------------------------------------------------------------------
// SH basis  (mirrors SHEval.h)
// ---------------------------------------------------------------------------
#define BASIS_MAX 25

void eval_sh_basis(float3 d, int basis_dim, thread float* out) {
    const float x = d.x, y = d.y, z = d.z;
    const float xx=x*x, yy=y*y, zz=z*z, xy=x*y, yz=y*z, xz=x*z;

    out[0] = 0.28209479177387814;
    if (basis_dim <= 1) return;

    out[1] = -0.4886025119029199 * y;
    out[2] =  0.4886025119029199 * z;
    out[3] = -0.4886025119029199 * x;
    if (basis_dim <= 4) return;

    out[4] =  1.0925484305920792  * xy;
    out[5] = -1.0925484305920792  * yz;
    out[6] =  0.31539156525252005 * (2.0*zz - xx - yy);
    out[7] = -1.0925484305920792  * xz;
    out[8] =  0.5462742152960396  * (xx - yy);
    if (basis_dim <= 9) return;

    out[9]  = -0.5900435899266435 * y * (3.0*xx - yy);
    out[10] =  2.890611442640554  * xy * z;
    out[11] = -0.4570457994644658 * y * (4.0*zz - xx - yy);
    out[12] =  0.3731763325901154 * z * (2.0*zz - 3.0*xx - 3.0*yy);
    out[13] = -0.4570457994644658 * x * (4.0*zz - xx - yy);
    out[14] =  1.445305721320277  * z * (xx - yy);
    out[15] = -0.5900435899266435 * x * (xx - 3.0*yy);
    if (basis_dim <= 16) return;

    out[16] =  2.5033429417967046 * xy * (xx - yy);
    out[17] = -1.7701307697799304 * yz * (3.0*xx - yy);
    out[18] =  0.9461746957575601 * xy * (7.0*zz - 1.0);
    out[19] = -0.6690465435572892 * yz * (7.0*zz - 3.0);
    out[20] =  0.10578554691520431 * (zz*(35.0*zz - 30.0) + 3.0);
    out[21] = -0.6690465435572892 * xz * (7.0*zz - 3.0);
    out[22] =  0.47308734787878004 * (xx - yy) * (7.0*zz - 1.0);
    out[23] = -1.7701307697799304 * xz * (xx - 3.0*yy);
    out[24] =  0.6258357354491761  * (xx*(xx-3.0*yy) - yy*(3.0*xx-yy));
}

float3 eval_sh_color(const device float* data, int base, int basis_dim,
                     thread float* basis) {
    float r=0, g=0, b=0;
    for (int i = 0; i < basis_dim; ++i) {
        r += basis[i] * data[base + i];
        g += basis[i] * data[base + basis_dim     + i];
        b += basis[i] * data[base + basis_dim * 2 + i];
    }
    return float3(1.0/(1.0+exp(-r)), 1.0/(1.0+exp(-g)), 1.0/(1.0+exp(-b)));
}

// ---------------------------------------------------------------------------
// Octree query  (mirrors OctreeQuery.h)
// ---------------------------------------------------------------------------
int query_octree(const device int* child, thread float3& xyz, int N, int N3,
                 thread float& cube_sz) {
    const float fN = (float)N;
    xyz = clamp(xyz, 0.0, 1.0 - 1e-6);
    int   ptr = 0;
    float sz  = fN;
    for (;;) {
        float index = 0.0;
        float tmp[3] = { xyz.x, xyz.y, xyz.z };
        for (int i = 0; i < 3; ++i) {
            tmp[i] *= fN;
            float idx = floor(tmp[i]);
            tmp[i]   -= idx;
            index     = index * fN + idx;
        }
        xyz = float3(tmp[0], tmp[1], tmp[2]);

        int sub_ptr = ptr + (int)index;
        int skip    = child[sub_ptr];
        if (skip == 0) { cube_sz = sz; return sub_ptr; }
        sz  *= fN;
        ptr += skip * N3;
    }
}

float dda_unit(float3 pos, float3 invdir) {
    float tmax = 1e4;
    float3 t1 = -pos * invdir;
    float3 t2 =  t1 + invdir;
    float3 hi = max(t1, t2);
    return min(tmax, min(hi.x, min(hi.y, hi.z)));
}

void dda_world(float3 cen, float3 invdir, float3 bmin, float3 bmax,
               thread float& tmin, thread float& tmax) {
    tmin = 0.0;  tmax = 1e4;
    float3 t1 = (bmin + 1e-6 - cen) * invdir;
    float3 t2 = (bmax - 1e-6 - cen) * invdir;
    float3 lo = min(t1, t2);
    float3 hi = max(t1, t2);
    tmin = max(tmin, max(lo.x, max(lo.y, lo.z)));
    tmax = min(tmax, min(hi.x, min(hi.y, hi.z)));
}

// ---------------------------------------------------------------------------
// Kernel
// ---------------------------------------------------------------------------
kernel void nerf_render(
    const device int*   tree_child  [[ buffer(0) ]],
    const device float* tree_data   [[ buffer(1) ]],
    constant TreeConstants&   tc    [[ buffer(2) ]],
    constant CameraConstants& cc    [[ buffer(3) ]],
    constant RenderOptions&   ro    [[ buffer(4) ]],
    texture2d<float, access::write> out_tex [[ texture(0) ]],
    uint2 gid [[ thread_position_in_grid ]]
) {
    if ((int)gid.x >= cc.width || (int)gid.y >= cc.height) return;

    // --- screen → world ray ---
    float local_x = ((float)gid.x - 0.5 * cc.width)  / cc.fx;
    float local_y = -((float)gid.y - 0.5 * cc.height) / cc.fy;

    // C2W rows
    float3 right  = float3(cc.transform[0], cc.transform[1], cc.transform[2]);
    float3 up     = float3(cc.transform[3], cc.transform[4], cc.transform[5]);
    float3 back   = float3(cc.transform[6], cc.transform[7], cc.transform[8]);
    float3 origin = float3(cc.transform[9], cc.transform[10], cc.transform[11]);

    float3 dir_world = normalize(local_x * right + local_y * up + (-1.0) * back);

    // --- transform into tree space ---
    float3 dir_scaled = dir_world * tc.scale;
    float  delta_scale = 1.0 / length(dir_scaled);
    float3 dir = normalize(dir_scaled);

    float3 cen    = tc.offset + tc.scale * origin;
    float3 invdir = 1.0 / (dir + 1e-9);

    // --- AABB ---
    float tmin, tmax_t;
    dda_world(cen, invdir, ro.bbox_min.xyz, ro.bbox_max.xyz, tmin, tmax_t);
    if (tmax_t < 0.0 || tmin > tmax_t) {
        out_tex.write(float4(ro.background, ro.background, ro.background, 0.0), gid);
        return;
    }

    // --- SH basis ---
    float basis[BASIS_MAX];
    for (int i = 0; i < BASIS_MAX; ++i) basis[i] = 0.0;
    if (tc.basis_format == 1)
        eval_sh_basis(normalize(dir_world), tc.basis_dim, basis);

    // --- ray march ---
    float  transmittance = 1.0;
    float3 color         = float3(0.0);
    float  t             = tmin;

    while (t < tmax_t) {
        float3 pos = cen + t * dir;
        float  cube_sz;
        float3 pos_frac = pos;
        int    sub_ptr  = query_octree(tree_child, pos_frac, tc.N, tc.N3, cube_sz);

        float t_sub  = dda_unit(pos_frac, invdir) / cube_sz;
        float delta  = t_sub + ro.step_size;

        float sigma = tree_data[sub_ptr * tc.data_dim + tc.data_dim - 1];

        if (sigma > ro.sigma_thresh) {
            float att    = exp(-delta * delta_scale * sigma);
            float weight = transmittance * (1.0 - att);

            float3 rgb;
            if (tc.basis_format == 1)
                rgb = eval_sh_color(tree_data, sub_ptr * tc.data_dim, tc.basis_dim, basis);
            else
                rgb = float3(tree_data[sub_ptr * tc.data_dim],
                             tree_data[sub_ptr * tc.data_dim + 1],
                             tree_data[sub_ptr * tc.data_dim + 2]);

            color         += rgb * weight;
            transmittance *= att;

            if (transmittance < ro.stop_thresh) {
                float s = 1.0 / (1.0 - transmittance);
                out_tex.write(float4(color * s, 1.0), gid);
                return;
            }
        }
        t += delta;
    }

    float remain = ro.background * transmittance;
    out_tex.write(float4(color + remain, 1.0 - transmittance), gid);
}
