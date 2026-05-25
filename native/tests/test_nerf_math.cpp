// test_nerf_math.cpp — Unit tests for NeRFMath.h, SHEval.h, OctreeQuery.h, Camera.h
//
// Build:  cmake --build build --target nerf_tests && ./build/nerf_tests
// Or:     clang++ -std=c++17 -I../src tests/test_nerf_math.cpp -o test_nerf_math && ./test_nerf_math

#include "NeRFMath.h"
#include "SHEval.h"
#include "Camera.h"

#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { ++g_pass; } else { \
        fprintf(stderr, "FAIL [%s:%d] %s\n", __FILE__, __LINE__, msg); \
        ++g_fail; \
    } \
} while (0)

#define CHECK_NEAR(a, b, eps, msg) CHECK(std::fabs((a)-(b)) < (eps), msg)

using namespace nerf;

// ---------------------------------------------------------------------------
// float3 / float4 basics
// ---------------------------------------------------------------------------
static void test_float3_ops() {
    float3 a(1, 2, 3), b(4, 5, 6);

    float3 sum = a + b;
    CHECK_NEAR(sum.x, 5, 1e-6, "float3 add x");
    CHECK_NEAR(sum.y, 7, 1e-6, "float3 add y");
    CHECK_NEAR(sum.z, 9, 1e-6, "float3 add z");

    float3 diff = b - a;
    CHECK_NEAR(diff.x, 3, 1e-6, "float3 sub x");

    float3 scaled = a * 2.f;
    CHECK_NEAR(scaled.x, 2, 1e-6, "float3 scale x");
    CHECK_NEAR(scaled.y, 4, 1e-6, "float3 scale y");

    float3 scaled2 = 3.f * a;
    CHECK_NEAR(scaled2.z, 9, 1e-6, "float3 pre-scale z");

    float3 prod = a * b;
    CHECK_NEAR(prod.x, 4, 1e-6, "float3 component mul x");
    CHECK_NEAR(prod.y, 10, 1e-6, "float3 component mul y");
    CHECK_NEAR(prod.z, 18, 1e-6, "float3 component mul z");

    float3 div = float3(6, 9, 12) / 3.f;
    CHECK_NEAR(div.x, 2, 1e-6, "float3 div x");

    float3 c(1, 0, 0);
    c += float3(0, 1, 0);
    CHECK_NEAR(c.x, 1, 1e-6, "+= x");
    CHECK_NEAR(c.y, 1, 1e-6, "+= y");

    float3 d(2, 3, 4);
    d *= 0.5f;
    CHECK_NEAR(d.x, 1, 1e-6, "*= x");

    float4 f(1, 2, 3, 4);
    CHECK_NEAR(f.w, 4, 1e-6, "float4 w");

    float4 g(float3(5, 6, 7), 8);
    CHECK_NEAR(g.x, 5, 1e-6, "float4 from float3 x");
    CHECK_NEAR(g.w, 8, 1e-6, "float4 from float3 w");
}

// ---------------------------------------------------------------------------
// Math helpers
// ---------------------------------------------------------------------------
static void test_math_helpers() {
    float3 a(1, 0, 0), b(0, 1, 0);
    CHECK_NEAR(dot(a, b), 0, 1e-6, "dot orthogonal");
    CHECK_NEAR(dot(a, a), 1, 1e-6, "dot unit self");

    CHECK_NEAR(length(float3(3, 4, 0)), 5, 1e-6, "length 3-4-5");

    float3 n = normalize(float3(0, 0, 5));
    CHECK_NEAR(n.z, 1, 1e-6, "normalize z");
    CHECK_NEAR(length(n), 1, 1e-6, "normalize unit length");

    float3 c = cross(float3(1, 0, 0), float3(0, 1, 0));
    CHECK_NEAR(c.x, 0, 1e-6, "cross x");
    CHECK_NEAR(c.y, 0, 1e-6, "cross y");
    CHECK_NEAR(c.z, 1, 1e-6, "cross z");

    CHECK_NEAR(clamp(1.5f, 0.f, 1.f), 1, 1e-6, "clamp high");
    CHECK_NEAR(clamp(-0.5f, 0.f, 1.f), 0, 1e-6, "clamp low");
    CHECK_NEAR(clamp(0.5f, 0.f, 1.f), 0.5, 1e-6, "clamp mid");

    CHECK_NEAR(saturate(2.f), 1, 1e-6, "saturate high");
    CHECK_NEAR(saturate(-1.f), 0, 1e-6, "saturate low");

    CHECK_NEAR(sigmoid(0.f), 0.5f, 1e-6, "sigmoid(0)");
    CHECK(sigmoid(10.f) > 0.99f, "sigmoid(10) near 1");
    CHECK(sigmoid(-10.f) < 0.01f, "sigmoid(-10) near 0");
}

// ---------------------------------------------------------------------------
// Matrix-vector multiply
// ---------------------------------------------------------------------------
static void test_mul() {
    // Identity
    float I[9] = {1,0,0, 0,1,0, 0,0,1};
    float3 v(3, 4, 5);
    float3 r = mul(I, v);
    CHECK_NEAR(r.x, 3, 1e-6, "mul identity x");
    CHECK_NEAR(r.y, 4, 1e-6, "mul identity y");
    CHECK_NEAR(r.z, 5, 1e-6, "mul identity z");

    // 90-degree rotation about Z (column-major layout in mul())
    // mul() accesses M[0]*v.x + M[3]*v.y + M[6]*v.z for row 0
    // So for a rotation that sends (1,0,0)->(0,1,0) and (0,1,0)->(-1,0,0):
    float Rz[9] = {0, 1, 0,  -1, 0, 0,  0, 0, 1};
    float3 rx = mul(Rz, float3(1, 0, 0));
    CHECK_NEAR(rx.x, 0, 1e-6, "Rz*(1,0,0) x");
    CHECK_NEAR(rx.y, 1, 1e-6, "Rz*(1,0,0) y");
}

// ---------------------------------------------------------------------------
// Half-float conversion
// ---------------------------------------------------------------------------
static void test_half_to_float() {
    // Zero
    CHECK_NEAR(half_to_float(0x0000), 0.f, 1e-10, "half 0");

    // Negative zero
    CHECK_NEAR(half_to_float(0x8000), 0.f, 1e-10, "half -0 magnitude");

    // 1.0 in fp16: sign=0, exp=15, mantissa=0 → 0x3C00
    CHECK_NEAR(half_to_float(0x3C00), 1.f, 1e-6, "half 1.0");

    // -1.0: 0xBC00
    CHECK_NEAR(half_to_float(0xBC00), -1.f, 1e-6, "half -1.0");

    // 0.5: sign=0, exp=14, mantissa=0 → 0x3800
    CHECK_NEAR(half_to_float(0x3800), 0.5f, 1e-6, "half 0.5");

    // Infinity: 0x7C00
    float inf = half_to_float(0x7C00);
    CHECK(std::isinf(inf) && inf > 0, "half +inf");

    // NaN: 0x7C01
    float nan = half_to_float(0x7C01);
    CHECK(std::isnan(nan), "half NaN");

    // Small denormalized: 0x0001 → smallest positive denorm = 2^-24 ≈ 5.96e-8
    float denorm = half_to_float(0x0001);
    CHECK(denorm > 0, "half denorm positive");
    CHECK(denorm < 1e-6, "half denorm small");
}

// ---------------------------------------------------------------------------
// SH evaluation
// ---------------------------------------------------------------------------
static void test_sh_eval() {
    // Degree 0 (basis_dim=1): constant over all directions
    float basis1[25] = {};
    eval_sh_basis(float3(1, 0, 0), 1, basis1);
    float expected_Y00 = 0.28209479177387814f;
    CHECK_NEAR(basis1[0], expected_Y00, 1e-6, "SH Y00 value");

    float basis1b[25] = {};
    eval_sh_basis(float3(0, 0, 1), 1, basis1b);
    CHECK_NEAR(basis1b[0], expected_Y00, 1e-6, "SH Y00 direction-independent");

    // Degree 1 (basis_dim=4): check orthogonality properties
    float bx[25] = {}, by[25] = {}, bz[25] = {};
    eval_sh_basis(float3(1, 0, 0), 4, bx);
    eval_sh_basis(float3(0, 1, 0), 4, by);
    eval_sh_basis(float3(0, 0, 1), 4, bz);

    // Y_1^0 = 0.4886 * z, so for dir=(0,0,1) → basis[2] should be 0.4886
    CHECK_NEAR(bz[2], 0.4886025119029199f, 1e-6, "SH Y10 at z-axis");
    // Y_1^{-1} = -0.4886 * y, so for dir=(0,1,0) → basis[1] = -0.4886
    CHECK_NEAR(by[1], -0.4886025119029199f, 1e-6, "SH Y1-1 at y-axis");

    // Degree 2 (basis_dim=9): verify a known value
    float b9[25] = {};
    float3 diag = normalize(float3(1, 1, 1));
    eval_sh_basis(diag, 9, b9);
    // Y_2^0 = 0.31539 * (2z^2 - x^2 - y^2), for (1,1,1)/sqrt(3):
    // each component = 1/sqrt(3), so x^2=y^2=z^2=1/3
    // 2*(1/3) - (1/3) - (1/3) = 0 → basis[6] should be 0
    CHECK_NEAR(b9[6], 0, 1e-6, "SH Y20 at diagonal is zero");

    // Full degree 4 (basis_dim=25): just verify it doesn't crash and Y00 still correct
    float b25[25] = {};
    eval_sh_basis(normalize(float3(1, 2, 3)), 25, b25);
    CHECK_NEAR(b25[0], expected_Y00, 1e-6, "SH Y00 with basis_dim=25");
}

// ---------------------------------------------------------------------------
// SH color evaluation
// ---------------------------------------------------------------------------
static void test_sh_color() {
    // With basis_dim=1, the color is sigmoid(coeff[0] * Y00) per channel
    float coeff[4] = {0.f, 0.f, 0.f, 1.f}; // R=0, G=0, B=0 SH coeff, sigma=1
    float basis[25] = {};
    eval_sh_basis(float3(1, 0, 0), 1, basis);

    float3 c = eval_sh_color(coeff, 1, basis);
    // sigmoid(0 * 0.282) = sigmoid(0) = 0.5
    CHECK_NEAR(c.x, 0.5f, 0.01f, "SH color R at zero coeff");
    CHECK_NEAR(c.y, 0.5f, 0.01f, "SH color G at zero coeff");
    CHECK_NEAR(c.z, 0.5f, 0.01f, "SH color B at zero coeff");

    // Large positive coefficient → sigmoid approaches 1
    float coeff2[4] = {100.f, 100.f, 100.f, 1.f};
    float3 c2 = eval_sh_color(coeff2, 1, basis);
    CHECK(c2.x > 0.99f, "SH color R with large positive coeff");
}

// ---------------------------------------------------------------------------
// Camera ray generation
// ---------------------------------------------------------------------------
static void test_camera_ray() {
    // Default camera: identity rotation, origin at (0,0,4), focal=1111.11
    Camera cam;
    cam.width = 800;
    cam.height = 800;
    cam.fx = cam.fy = 1111.11f;
    // Identity C2W
    float identity_transform[12] = {1,0,0, 0,1,0, 0,0,1, 0,0,4};
    std::memcpy(cam.transform, identity_transform, sizeof(identity_transform));

    // Center pixel: ray should point along -back = (0,0,-1)
    Ray center = make_ray(cam, 400, 400);
    CHECK_NEAR(center.origin.x, 0, 1e-6, "center ray origin x");
    CHECK_NEAR(center.origin.z, 4, 1e-6, "center ray origin z");
    CHECK_NEAR(center.dir.z, -1, 0.01, "center ray dir z (approx -1)");
    CHECK(std::fabs(center.dir.x) < 0.01, "center ray dir x near 0");
    CHECK(std::fabs(center.dir.y) < 0.01, "center ray dir y near 0");

    // Corner pixel (0,0): direction should lean towards +x (right) and +y (up) in cam space
    // local_x = (0 - 400) / 1111.11 = -0.36, local_y = -(0 - 400) / 1111.11 = +0.36
    // So camera-space direction is (-0.36, 0.36, -1), transform is identity
    Ray corner = make_ray(cam, 0, 0);
    CHECK(corner.dir.x < 0, "corner ray dir x negative (left side of image)");
    CHECK(corner.dir.y > 0, "corner ray dir y positive (top of image, y flipped)");

    // look_at: camera at (4,0,0) looking at origin
    Camera la = Camera::look_at(float3(4, 0, 0), float3(0, 0, 0), float3(0, 0, 1),
                                800, 800, 1111.11f);
    Ray la_center = make_ray(la, 400, 400);
    // Center ray should point toward origin: roughly (-1, 0, 0)
    CHECK(la_center.dir.x < -0.9, "look_at center ray points toward origin");
    CHECK_NEAR(la_center.origin.x, 4, 1e-6, "look_at origin x");
}

// ---------------------------------------------------------------------------
// float3x3
// ---------------------------------------------------------------------------
static void test_float3x3() {
    float3x3 m;
    for (int i = 0; i < 9; ++i)
        CHECK_NEAR(m.m[i], 0, 1e-10, "float3x3 default zero");
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------
int main() {
    test_float3_ops();
    test_math_helpers();
    test_mul();
    test_half_to_float();
    test_sh_eval();
    test_sh_color();
    test_camera_ray();
    test_float3x3();

    fprintf(stderr, "\n--- Results: %d passed, %d failed ---\n", g_pass, g_fail);
    return g_fail > 0 ? 1 : 0;
}
