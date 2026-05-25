#pragma once
// Camera.h — Pinhole camera model.
//
// `transform` is the 4×3 camera-to-world matrix stored column-major
// as 12 floats: [R|t] where columns are right, up, back, origin.
// This matches volrend's Camera::transform layout so existing camera
// poses can be plugged in without conversion.

#include "NeRFMath.h"
#include <cmath>

namespace nerf {

struct Camera {
    // Intrinsics
    int   width  = 800;
    int   height = 800;
    float fx     = 1111.11f;
    float fy     = 1111.11f;

    // Extrinsics — 4×3 C2W (column-major, 12 floats)
    // Columns: right(0-2), up(3-5), back(6-8), origin(9-11)
    float transform[12] = {
        1,0,0,  // right
        0,1,0,  // up
        0,0,1,  // back
        0,0,4   // camera origin (4 units back from origin)
    };

    // Build a simple look-at camera pointing toward the origin.
    // azimuth / elevation in radians.
    static Camera look_at(float3 eye, float3 target, float3 world_up,
                          int w, int h, float focal_px) {
        Camera cam;
        cam.width  = w;
        cam.height = h;
        cam.fx = cam.fy = focal_px;

        float3 back  = normalize(eye - target);
        float3 right = normalize(cross(world_up, back));
        float3 up    = cross(back, right);

        // Column-major [right | up | back | eye]
        cam.transform[0]  = right.x; cam.transform[1]  = right.y; cam.transform[2]  = right.z;
        cam.transform[3]  = up.x;    cam.transform[4]  = up.y;    cam.transform[5]  = up.z;
        cam.transform[6]  = back.x;  cam.transform[7]  = back.y;  cam.transform[8]  = back.z;
        cam.transform[9]  = eye.x;   cam.transform[10] = eye.y;   cam.transform[11] = eye.z;
        return cam;
    }
};

// Generate a world-space ray for pixel (ix, iy).
// Mirrors volrend's screen2worlddir.
inline Ray make_ray(const Camera& cam, int ix, int iy) {
    // Unproject pixel into camera space
    float local[3] = {
         (ix - 0.5f * cam.width)  / cam.fx,
        -(iy - 0.5f * cam.height) / cam.fy,
        -1.f
    };

    // Rotate by C2W (first 3×3 block of transform)
    float3 dir = normalize(mul(cam.transform, float3(local[0], local[1], local[2])));
    float3 cen = { cam.transform[9], cam.transform[10], cam.transform[11] };

    return { cen, dir };
}

} // namespace nerf
