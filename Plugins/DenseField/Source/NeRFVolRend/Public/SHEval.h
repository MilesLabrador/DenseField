#pragma once
// SHEval.h — Real spherical harmonic basis functions up to degree 4 (25 coeff).
//
// Identical math is reproduced verbatim in:
//   shaders/NeRFSHEval.ush   (HLSL — UE5)
//   shaders/NeRFVolumeRender.metal (MSL — Metal)
//
// Coefficients from https://github.com/google/spherical-harmonics
// (same source used by the original volrend CUDA kernel).

#include "NeRFMath.h"

namespace nerf {

// Evaluate up to `basis_dim` real SH basis functions for direction `dir`
// (must be unit length).  `out` must point to at least `basis_dim` floats.
//
// Supported basis_dim: 1, 4, 9, 16, 25
inline void eval_sh_basis(const float3& dir, int basis_dim, float* out) {
    const float x = dir.x, y = dir.y, z = dir.z;
    const float xx = x*x, yy = y*y, zz = z*z;
    const float xy = x*y, yz = y*z, xz = x*z;

    // Degree 0
    out[0] = 0.28209479177387814f;
    if (basis_dim <= 1) return;

    // Degree 1
    out[1] = -0.4886025119029199f * y;
    out[2] =  0.4886025119029199f * z;
    out[3] = -0.4886025119029199f * x;
    if (basis_dim <= 4) return;

    // Degree 2
    out[4] =  1.0925484305920792f  * xy;
    out[5] = -1.0925484305920792f  * yz;
    out[6] =  0.31539156525252005f * (2.f*zz - xx - yy);
    out[7] = -1.0925484305920792f  * xz;
    out[8] =  0.5462742152960396f  * (xx - yy);
    if (basis_dim <= 9) return;

    // Degree 3
    out[9]  = -0.5900435899266435f * y * (3.f*xx - yy);
    out[10] =  2.890611442640554f  * xy * z;
    out[11] = -0.4570457994644658f * y * (4.f*zz - xx - yy);
    out[12] =  0.3731763325901154f * z * (2.f*zz - 3.f*xx - 3.f*yy);
    out[13] = -0.4570457994644658f * x * (4.f*zz - xx - yy);
    out[14] =  1.445305721320277f  * z * (xx - yy);
    out[15] = -0.5900435899266435f * x * (xx - 3.f*yy);
    if (basis_dim <= 16) return;

    // Degree 4
    out[16] =  2.5033429417967046f * xy * (xx - yy);
    out[17] = -1.7701307697799304f * yz * (3.f*xx - yy);
    out[18] =  0.9461746957575601f * xy * (7.f*zz - 1.f);
    out[19] = -0.6690465435572892f * yz * (7.f*zz - 3.f);
    out[20] =  0.10578554691520431f * (zz*(35.f*zz - 30.f) + 3.f);
    out[21] = -0.6690465435572892f * xz * (7.f*zz - 3.f);
    out[22] =  0.47308734787878004f * (xx - yy) * (7.f*zz - 1.f);
    out[23] = -1.7701307697799304f * xz * (xx - 3.f*yy);
    out[24] =  0.6258357354491761f  *
               (xx*(xx - 3.f*yy) - yy*(3.f*xx - yy));
}

// Evaluate the radiance colour for a given view direction from per-node
// SH coefficients.  `coeff` points to the start of this node's data row:
//   coeff[channel * basis_dim + k]  for channel in {R,G,B} and basis k.
// Returns the sigmoid-activated RGB colour (in [0,1]).
inline float3 eval_sh_color(const float* coeff, int basis_dim, const float* basis) {
    float3 rgb(0.f);
    const float* r = coeff;
    const float* g = coeff + basis_dim;
    const float* b = coeff + basis_dim * 2;
    for (int i = 0; i < basis_dim; ++i) {
        rgb.x += basis[i] * r[i];
        rgb.y += basis[i] * g[i];
        rgb.z += basis[i] * b[i];
    }
    // Sigmoid activation matches the volrend kernel
    return { sigmoid(rgb.x), sigmoid(rgb.y), sigmoid(rgb.z) };
}

} // namespace nerf
