// NeRFShaders.cpp
// Shader and uniform-buffer registration — compiled exactly ONCE.
// IMPLEMENT_GLOBAL_SHADER_PARAMETER_STRUCT / IMPLEMENT_GLOBAL_SHADER must
// never be placed in a header because every including TU gets its own copy,
// leading to duplicate-symbol linker errors.

#include "NeRFShaders.h"

// The cbuffers are declared in NeRFTypes.ush using UB_CB_DEFINITION_START/END.
// UE5 binds C++ uniform buffer data to them at runtime by matching the names
// registered here to the cbuffer names found via shader reflection.
IMPLEMENT_GLOBAL_SHADER_PARAMETER_STRUCT(FNeRFTreeConstants,   "NeRFTreeConstants");
IMPLEMENT_GLOBAL_SHADER_PARAMETER_STRUCT(FNeRFCameraConstants, "NeRFCameraConstants");
IMPLEMENT_GLOBAL_SHADER_PARAMETER_STRUCT(FNeRFRenderOptions,   "NeRFRenderOptions");

// Pixel shader — see NeRFVolumeRender.usf MainPS.
// Using SF_Pixel instead of SF_Compute lets Metal read the hardware
// depth-stencil texture correctly in the fragment stage.
IMPLEMENT_GLOBAL_SHADER(FNeRFVolumeRenderPS,
    "/Plugin/NeRFVolRend/NeRFVolumeRender.usf", "MainPS", SF_Pixel);