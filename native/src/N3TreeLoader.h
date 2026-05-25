#pragma once
// N3TreeLoader.h — Loads a PlenOctree (N3Tree) from a volrend-style .npz file.
//
// GPU memory layout (matches StructuredBuffer layout used by both the Metal
// and UE5 HLSL compute shaders):
//
//   child[]  — int32,  [capacity * N^3]          (flat, row-major)
//   data[]   — float32,[capacity * N^3 * data_dim] (fp16→fp32 on load)
//
// The sigma value for a voxel is data[sub_ptr * data_dim + data_dim - 1].
// The SH coefficients are data[sub_ptr * data_dim + channel * basis_dim + i].

#include "NeRFMath.h"
#include "cnpy.h"
#include <vector>
#include <string>
#include <cstdint>
#include <cassert>
#include <cstdio>

namespace nerf {

// ---------------------------------------------------------------------------
// Data format descriptor
// ---------------------------------------------------------------------------
enum class BasisFormat { RGBA, SH, SG, ASG };

struct DataFormat {
    BasisFormat format   = BasisFormat::SH;
    int         basis_dim = 9;  // e.g. 9 for SH degree 2
};

// ---------------------------------------------------------------------------
// N3Tree — CPU-side representation; GPU upload is backend-specific
// ---------------------------------------------------------------------------
struct N3Tree {
    // Flat GPU-upload-ready buffers
    std::vector<int32_t> child; // [capacity * N3]
    std::vector<float>   data;  // [capacity * N3 * data_dim]  (fp16 → fp32)

    // Scene transform: world_pos = offset + scale * unit_pos
    float offset[3] = {0, 0, 0};
    float scale[3]  = {1, 1, 1};

    int N        = 2;   // branching factor (always 2 for lego.npz)
    int N3       = 8;   // N^3
    int data_dim = 28;  // 1 sigma + 3*basis_dim (e.g. 1+27=28 for SH9)
    int capacity = 0;   // number of tree nodes

    DataFormat data_format;

    // NDC (for front-facing NeRF scenes); lego.npz does not use NDC
    bool  use_ndc     = false;
    float ndc_width   = -1.f;
    float ndc_height  = -1.f;
    float ndc_focal   = -1.f;
};

// ---------------------------------------------------------------------------
// Load N3Tree from an .npz produced by volrend / PlenOctrees training
// ---------------------------------------------------------------------------
inline N3Tree load_n3tree(const std::string& path) {
    N3Tree tree;

    cnpy::npz_t npz = cnpy::npz_load(path);

    // ---- data_dim -----------------------------------------------------------
    {
        auto& node = npz.at("data_dim");
        tree.data_dim = static_cast<int>(*node.data<int64_t>());
    }

    // ---- data_format --------------------------------------------------------
    if (npz.count("data_format")) {
        auto& df_node = npz.at("data_format");
        // Stored as 4-byte unicode in Python; strip padding bytes
        std::string raw(df_node.data_holder.begin(), df_node.data_holder.end());
        std::string fmt;
        for (size_t i = 0; i < raw.size(); i += 4)
            fmt.push_back(raw[i]);
        // Parse "SH9", "SH16", "SG25", "RGBA" …
        size_t split = fmt.find_first_of("0123456789");
        if (split != std::string::npos) {
            int dim = std::atoi(fmt.c_str() + split);
            std::string tag = fmt.substr(0, split);
            tree.data_format.basis_dim = dim;
            if      (tag == "SH")  tree.data_format.format = BasisFormat::SH;
            else if (tag == "SG")  tree.data_format.format = BasisFormat::SG;
            else if (tag == "ASG") tree.data_format.format = BasisFormat::ASG;
            else                   tree.data_format.format = BasisFormat::RGBA;
        } else {
            tree.data_format.format    = BasisFormat::RGBA;
            tree.data_format.basis_dim = -1;
        }
    } else {
        // Legacy: infer from data_dim
        if (tree.data_dim == 4) {
            tree.data_format.format    = BasisFormat::RGBA;
            tree.data_format.basis_dim = -1;
        } else {
            tree.data_format.format    = BasisFormat::SH;
            tree.data_format.basis_dim = (tree.data_dim - 1) / 3;
        }
    }
    fprintf(stderr, "[N3Tree] data_dim=%d  basis_dim=%d\n",
            tree.data_dim, tree.data_format.basis_dim);

    // ---- scale / invradius --------------------------------------------------
    if (npz.count("invradius3")) {
        const float* s = npz.at("invradius3").data<float>();
        tree.scale[0] = s[0]; tree.scale[1] = s[1]; tree.scale[2] = s[2];
    } else {
        float s = static_cast<float>(*npz.at("invradius").data<double>());
        tree.scale[0] = tree.scale[1] = tree.scale[2] = s;
    }

    // ---- offset -------------------------------------------------------------
    {
        const float* o = npz.at("offset").data<float>();
        tree.offset[0] = o[0]; tree.offset[1] = o[1]; tree.offset[2] = o[2];
    }
    fprintf(stderr, "[N3Tree] offset=(%.3f,%.3f,%.3f)  scale=(%.3f,%.3f,%.3f)\n",
            tree.offset[0], tree.offset[1], tree.offset[2],
            tree.scale[0],  tree.scale[1],  tree.scale[2]);

    // ---- child array --------------------------------------------------------
    {
        auto& cn = npz.at("child");
        tree.N  = static_cast<int>(cn.shape[1]); // shape: [capacity, N, N, N]
        tree.N3 = tree.N * tree.N * tree.N;
        tree.capacity = static_cast<int>(cn.shape[0]);

        const int32_t* src = cn.data<int32_t>();
        tree.child.assign(src, src + (size_t)tree.capacity * tree.N3);
    }
    fprintf(stderr, "[N3Tree] N=%d  capacity=%d  total_nodes=%zu\n",
            tree.N, tree.capacity, tree.child.size());

    // ---- data array (fp16 → fp32) -------------------------------------------
    {
        // Could be quantized or plain half-float
        auto& dn = npz.at("data");
        size_t total = (size_t)tree.capacity * tree.N3 * tree.data_dim;
        tree.data.resize(total);

        assert(dn.word_size == 2 && "data array must be float16");
        const uint16_t* src = reinterpret_cast<const uint16_t*>(dn.data_holder.data());
        for (size_t i = 0; i < total; ++i)
            tree.data[i] = half_to_float(src[i]);
    }
    fprintf(stderr, "[N3Tree] data array loaded (%zu floats)\n", tree.data.size());

    return tree;
}

} // namespace nerf
