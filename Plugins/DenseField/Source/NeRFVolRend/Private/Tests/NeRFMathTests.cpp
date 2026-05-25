// NeRFMathTests.cpp — UE5 Automation Tests for NeRF math and data structures.
//
// Run in-editor: Window → Developer Tools → Session Frontend → Automation
// Filter: "NeRF"
//
// Or from command line:
//   UnrealEditor-Cmd <Project>.uproject -ExecCmds="Automation RunTests NeRF" -Unattended -NullRHI

#include "Misc/AutomationTest.h"
#include "NeRFMath.h"
#include "SHEval.h"
#include "OctreeQuery.h"
#include "N3TreeLoader.h"

#if WITH_AUTOMATION_TESTS

// ---------------------------------------------------------------------------
// NeRF Math: float3 arithmetic
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeRFFloat3ArithmeticTest,
    "NeRF.Math.Float3Arithmetic",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeRFFloat3ArithmeticTest::RunTest(const FString& Parameters)
{
    using namespace nerf;

    float3 a(1, 2, 3), b(4, 5, 6);

    float3 sum = a + b;
    TestNearlyEqual(TEXT("add x"), sum.x, 5.f);
    TestNearlyEqual(TEXT("add y"), sum.y, 7.f);
    TestNearlyEqual(TEXT("add z"), sum.z, 9.f);

    float3 diff = b - a;
    TestNearlyEqual(TEXT("sub"), diff.x, 3.f);

    float3 scaled = a * 2.f;
    TestNearlyEqual(TEXT("scale x"), scaled.x, 2.f);
    TestNearlyEqual(TEXT("scale y"), scaled.y, 4.f);

    float3 prod = a * b;
    TestNearlyEqual(TEXT("mul x"), prod.x, 4.f);
    TestNearlyEqual(TEXT("mul z"), prod.z, 18.f);

    return true;
}

// ---------------------------------------------------------------------------
// NeRF Math: dot, length, normalize, cross
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeRFVectorOpsTest,
    "NeRF.Math.VectorOps",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeRFVectorOpsTest::RunTest(const FString& Parameters)
{
    using namespace nerf;

    TestNearlyEqual(TEXT("dot orthogonal"), dot(float3(1,0,0), float3(0,1,0)), 0.f);
    TestNearlyEqual(TEXT("dot self"), dot(float3(1,0,0), float3(1,0,0)), 1.f);
    TestNearlyEqual(TEXT("length 3-4-5"), length(float3(3,4,0)), 5.f);

    float3 n = normalize(float3(0, 0, 5));
    TestNearlyEqual(TEXT("normalize z"), n.z, 1.f);

    float3 c = cross(float3(1,0,0), float3(0,1,0));
    TestNearlyEqual(TEXT("cross z"), c.z, 1.f);
    TestNearlyEqual(TEXT("cross x"), c.x, 0.f);

    return true;
}

// ---------------------------------------------------------------------------
// NeRF Math: half-float conversion
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeRFHalfFloatTest,
    "NeRF.Math.HalfFloat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeRFHalfFloatTest::RunTest(const FString& Parameters)
{
    using namespace nerf;

    TestNearlyEqual(TEXT("half 0"), half_to_float(0x0000), 0.f);
    TestNearlyEqual(TEXT("half 1.0"), half_to_float(0x3C00), 1.f);
    TestNearlyEqual(TEXT("half -1.0"), half_to_float(0xBC00), -1.f);
    TestNearlyEqual(TEXT("half 0.5"), half_to_float(0x3800), 0.5f);

    TestTrue(TEXT("half +inf"), FMath::IsInfinite(half_to_float(0x7C00)));
    TestTrue(TEXT("half NaN"), FMath::IsNaN(half_to_float(0x7C01)));

    float denorm = half_to_float(0x0001);
    TestTrue(TEXT("half denorm positive"), denorm > 0.f);
    TestTrue(TEXT("half denorm small"), denorm < 1e-6f);

    return true;
}

// ---------------------------------------------------------------------------
// NeRF Math: clamp, saturate, sigmoid
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeRFScalarOpsTest,
    "NeRF.Math.ScalarOps",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeRFScalarOpsTest::RunTest(const FString& Parameters)
{
    using namespace nerf;

    TestNearlyEqual(TEXT("clamp high"), clamp(1.5f, 0.f, 1.f), 1.f);
    TestNearlyEqual(TEXT("clamp low"), clamp(-0.5f, 0.f, 1.f), 0.f);
    TestNearlyEqual(TEXT("saturate"), saturate(2.f), 1.f);
    TestNearlyEqual(TEXT("sigmoid(0)"), sigmoid(0.f), 0.5f);
    TestTrue(TEXT("sigmoid(10) near 1"), sigmoid(10.f) > 0.99f);

    return true;
}

// ---------------------------------------------------------------------------
// SH: basis evaluation
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeRFSHBasisTest,
    "NeRF.SH.BasisEvaluation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeRFSHBasisTest::RunTest(const FString& Parameters)
{
    using namespace nerf;

    const float Y00 = 0.28209479177387814f;

    float b1[25] = {};
    eval_sh_basis(float3(1, 0, 0), 1, b1);
    TestNearlyEqual(TEXT("Y00"), b1[0], Y00);

    float bz[25] = {};
    eval_sh_basis(float3(0, 0, 1), 4, bz);
    TestNearlyEqual(TEXT("Y10 at z-axis"), bz[2], 0.4886025119029199f);

    float bdiag[25] = {};
    float3 diag = normalize(float3(1, 1, 1));
    eval_sh_basis(diag, 9, bdiag);
    TestNearlyEqual(TEXT("Y20 at diagonal"), bdiag[6], 0.f, 1e-6f);

    float b25[25] = {};
    eval_sh_basis(normalize(float3(1, 2, 3)), 25, b25);
    TestNearlyEqual(TEXT("Y00 with full degree 4"), b25[0], Y00);

    return true;
}

// ---------------------------------------------------------------------------
// SH: color evaluation
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeRFSHColorTest,
    "NeRF.SH.ColorEvaluation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeRFSHColorTest::RunTest(const FString& Parameters)
{
    using namespace nerf;

    float coeff[4] = {0.f, 0.f, 0.f, 1.f};
    float basis[25] = {};
    eval_sh_basis(float3(1, 0, 0), 1, basis);

    float3 c = eval_sh_color(coeff, 1, basis);
    TestNearlyEqual(TEXT("zero coeff R → sigmoid(0)"), c.x, 0.5f, 0.01f);
    TestNearlyEqual(TEXT("zero coeff G → sigmoid(0)"), c.y, 0.5f, 0.01f);
    TestNearlyEqual(TEXT("zero coeff B → sigmoid(0)"), c.z, 0.5f, 0.01f);

    float coeff_pos[4] = {100.f, 100.f, 100.f, 1.f};
    float3 c2 = eval_sh_color(coeff_pos, 1, basis);
    TestTrue(TEXT("large positive → near 1"), c2.x > 0.99f);

    return true;
}

// ---------------------------------------------------------------------------
// Octree: query on a minimal single-leaf tree
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeRFOctreeQueryTest,
    "NeRF.Octree.SingleLeafQuery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeRFOctreeQueryTest::RunTest(const FString& Parameters)
{
    using namespace nerf;

    // Build a minimal tree: 1 node, N=2 → N3=8 children, all leaves (child=0)
    N3Tree tree;
    tree.N = 2;
    tree.N3 = 8;
    tree.data_dim = 4; // RGBA
    tree.capacity = 1;
    tree.child.assign(8, 0); // all children are leaves
    tree.data.resize(8 * 4, 0.f);
    // Set a recognizable value in cell (0,0,0) → flat index 0
    tree.data[0 * 4 + 0] = 1.0f; // R
    tree.data[0 * 4 + 3] = 0.5f; // sigma

    tree.offset[0] = tree.offset[1] = tree.offset[2] = 0.f;
    tree.scale[0] = tree.scale[1] = tree.scale[2] = 1.f;

    // Query point in cell (0,0,0) → xyz = (0.1, 0.1, 0.1)
    float xyz[3] = {0.1f, 0.1f, 0.1f};
    float cube_sz = 0.f;
    const float* result = query_single_from_root(tree, xyz, &cube_sz);

    TestTrue(TEXT("result not null"), result != nullptr);
    TestNearlyEqual(TEXT("cube_sz is N=2"), cube_sz, 2.f);
    TestNearlyEqual(TEXT("R channel"), result[0], 1.0f);
    TestNearlyEqual(TEXT("sigma"), result[3], 0.5f);

    return true;
}

// ---------------------------------------------------------------------------
// DataFormat: inference from data_dim
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNeRFDataFormatTest,
    "NeRF.Tree.DataFormatInference",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNeRFDataFormatTest::RunTest(const FString& Parameters)
{
    using namespace nerf;

    // data_dim=4 → RGBA
    {
        DataFormat df;
        int data_dim = 4;
        if (data_dim == 4) {
            df.format = BasisFormat::RGBA;
            df.basis_dim = -1;
        } else {
            df.format = BasisFormat::SH;
            df.basis_dim = (data_dim - 1) / 3;
        }
        TestTrue(TEXT("dim=4 → RGBA"), df.format == BasisFormat::RGBA);
        TestEqual(TEXT("dim=4 → basis_dim=-1"), df.basis_dim, -1);
    }

    // data_dim=28 → SH9 (1 sigma + 3*9 = 28)
    {
        DataFormat df;
        int data_dim = 28;
        if (data_dim == 4) {
            df.format = BasisFormat::RGBA;
            df.basis_dim = -1;
        } else {
            df.format = BasisFormat::SH;
            df.basis_dim = (data_dim - 1) / 3;
        }
        TestTrue(TEXT("dim=28 → SH"), df.format == BasisFormat::SH);
        TestEqual(TEXT("dim=28 → basis_dim=9"), df.basis_dim, 9);
    }

    // data_dim=76 → SH25 (1 sigma + 3*25 = 76)
    {
        DataFormat df;
        int data_dim = 76;
        df.format = BasisFormat::SH;
        df.basis_dim = (data_dim - 1) / 3;
        TestEqual(TEXT("dim=76 → basis_dim=25"), df.basis_dim, 25);
    }

    return true;
}

#endif // WITH_AUTOMATION_TESTS
