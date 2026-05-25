#pragma once
// NeRFMath.h — Portable math primitives shared by the CPU renderer, the Metal
// shader, and the UE5 HLSL shaders.  Only standard C++ here; no CUDA, no GLM,
// no framework headers.  The HLSL/MSL shaders mirror this math using their
// built-in float3/float4 types.

#include <cmath>
#include <algorithm>

namespace nerf {

// ---------------------------------------------------------------------------
// float3 / float4
// ---------------------------------------------------------------------------
struct float3 {
    float x, y, z;
    float3() : x(0), y(0), z(0) {}
    float3(float x, float y, float z) : x(x), y(y), z(z) {}
    explicit float3(float s) : x(s), y(s), z(s) {}
};

struct float4 {
    float x, y, z, w;
    float4() : x(0), y(0), z(0), w(0) {}
    float4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}
    float4(float3 v, float w) : x(v.x), y(v.y), z(v.z), w(w) {}
};

// ---------------------------------------------------------------------------
// float3x3 — row-major (matches HLSL float3x3 row-major convention).
// The camera transform is stored as float[9] in the same order.
// ---------------------------------------------------------------------------
struct float3x3 {
    float m[9]; // m[row*3+col]
    float3x3() { for (auto& v : m) v = 0.f; }
};

// ---------------------------------------------------------------------------
// Ray
// ---------------------------------------------------------------------------
struct Ray {
    float3 origin;
    float3 dir;   // must be normalised before passing to trace_ray
};

// ---------------------------------------------------------------------------
// Arithmetic operators
// ---------------------------------------------------------------------------
inline float3 operator+(float3 a, float3 b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
inline float3 operator-(float3 a, float3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
inline float3 operator*(float3 a, float  s) { return {a.x*s,   a.y*s,   a.z*s  }; }
inline float3 operator*(float  s, float3 a) { return a * s; }
inline float3 operator*(float3 a, float3 b) { return {a.x*b.x, a.y*b.y, a.z*b.z}; }
inline float3 operator/(float3 a, float  s) { return a * (1.f / s); }
inline float3& operator+=(float3& a, float3 b) { a.x+=b.x; a.y+=b.y; a.z+=b.z; return a; }
inline float3& operator*=(float3& a, float  s) { a.x*=s;   a.y*=s;   a.z*=s;   return a; }

// ---------------------------------------------------------------------------
// Math helpers (names match HLSL built-ins for easy porting)
// ---------------------------------------------------------------------------
inline float  dot(float3 a, float3 b)  { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline float  length(float3 v)         { return std::sqrt(dot(v, v)); }
inline float3 normalize(float3 v)      { return v / length(v); }
inline float3 cross(float3 a, float3 b) {
    return { a.y*b.z - a.z*b.y,
             a.z*b.x - a.x*b.z,
             a.x*b.y - a.y*b.x };
}

inline float clamp(float v, float lo, float hi) { return std::min(std::max(v, lo), hi); }
inline float3 clamp(float3 v, float lo, float hi) {
    return { clamp(v.x, lo, hi), clamp(v.y, lo, hi), clamp(v.z, lo, hi) };
}
inline float saturate(float v)  { return clamp(v, 0.f, 1.f); }
inline float sigmoid(float x)   { return 1.f / (1.f + std::exp(-x)); }

// Matrix-vector: out = M * v  (M is row-major float[9])
inline float3 mul(const float* M, float3 v) {
    return {
        M[0]*v.x + M[3]*v.y + M[6]*v.z,
        M[1]*v.x + M[4]*v.y + M[7]*v.z,
        M[2]*v.x + M[5]*v.y + M[8]*v.z
    };
}

// ---------------------------------------------------------------------------
// Half-float helpers (IEEE 754 fp16 ↔ float32)
// Used when loading the N3Tree data array (stored as fp16 in the .npz)
// ---------------------------------------------------------------------------
inline float half_to_float(uint16_t h) {
    uint32_t sign     = (h >> 15) & 0x1;
    uint32_t exponent = (h >> 10) & 0x1f;
    uint32_t mantissa =  h        & 0x3ff;

    uint32_t f;
    if (exponent == 0) {
        if (mantissa == 0) {
            f = sign << 31;
        } else {
            // Denormalised
            exponent = 1;
            while (!(mantissa & 0x400)) { mantissa <<= 1; --exponent; }
            mantissa &= 0x3ff;
            f = (sign << 31) | ((exponent + (127 - 15)) << 23) | (mantissa << 13);
        }
    } else if (exponent == 31) {
        f = (sign << 31) | 0x7f800000 | (mantissa << 13); // inf / NaN
    } else {
        f = (sign << 31) | ((exponent + (127 - 15)) << 23) | (mantissa << 13);
    }
    float result;
    std::memcpy(&result, &f, 4);
    return result;
}

} // namespace nerf
