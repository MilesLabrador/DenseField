#pragma once
// OctreeQuery.h — CPU port of volrend's `query_single_from_root`.
//
// The same traversal is reproduced in:
//   shaders/NeRFOctreeQuery.ush  (HLSL — UE5)
//   shaders/NeRFVolumeRender.metal (MSL — Metal)
//
// Algorithm (from volrend/include/volrend/internal/n3tree_query.hpp):
//   For each octree level:
//     1. Multiply the query point by N → identify which child cell [0..N^3)
//     2. child[ptr + cell_idx] == 0  → this is a leaf; return data pointer
//     3. child[ptr + cell_idx] != 0  → descend: ptr += skip * N^3
//   cube_sz tracks the effective voxel size at the reached level.

#include "NeRFMath.h"
#include "N3TreeLoader.h"

namespace nerf {

// Returns the float* to the start of the matched node's data row, and writes
// the voxel "cube_sz" (used for step-size computation in trace_ray).
// xyz is modified in place (becomes fractional position inside the leaf cell).
inline const float* query_single_from_root(
        const N3Tree& tree,
        float  xyz[3],
        float* cube_sz_out)
{
    const float fN = static_cast<float>(tree.N);
    // Clamp into [0, 1)
    for (int i = 0; i < 3; ++i)
        xyz[i] = std::min(std::max(xyz[i], 0.f), 1.f - 1e-6f);

    int64_t ptr      = 0;
    float   cube_sz  = fN;

    while (true) {
        // Compute child index within the current N^3 block
        float index = 0.f;
        for (int i = 0; i < 3; ++i) {
            xyz[i]      *= fN;
            float idx_i  = std::floor(xyz[i]);
            index        = index * fN + idx_i;
            xyz[i]      -= idx_i;   // keep fractional part
        }

        const int64_t sub_ptr = ptr + static_cast<int32_t>(index);
        const int32_t skip    = tree.child[sub_ptr];

        if (skip == 0) {
            // Leaf reached
            *cube_sz_out = cube_sz;
            return &tree.data[sub_ptr * tree.data_dim];
        }

        // Internal node: descend
        cube_sz *= fN;
        ptr     += static_cast<int64_t>(skip) * tree.N3;
    }
}

} // namespace nerf
