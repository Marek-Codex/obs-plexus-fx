#include "ChromaKeyFilter.hpp"
#include "ColorGradeFilter.hpp"
#include "CustomShaderFilter.hpp"
#include "RetroFxFilter.hpp"
#include "SdfEffectsFilter.hpp"
#include "ShapeMaskFilter.hpp"
#include "SourceMirror.hpp"
#include "Transform3DFilter.hpp"

#include <obs-module.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-plexus-fx", "en-US")

EXPORT const char *obs_module_name(void)
{
    return "OBS Plexus FX";
}

EXPORT const char *obs_module_description(void)
{
    return "Free, native OBS Studio 33+ visual effects suite: 3D Transform & 4-Corner Pin, Analytical Shape / Heart / Image / Adjustment Masking, Jump-Flood SDF Outline/Glow/Shadow, Color Grade & .cube LUTs, Linear-RGB Chroma Keyer, Cycle-Safe Source Mirror, Retro CRT/VHS/Glitch/Bayer Dither, and Audio-Reactive Custom Shader Runner.";
}

EXPORT const char *obs_module_author(void)
{
    return "Marek (Plexus Forge)";
}

bool obs_module_load(void)
{
    register_plexus_fx_transform3d_filter();
    register_plexus_fx_shape_mask_filter();
    register_plexus_fx_sdf_effects_filter();
    register_plexus_fx_color_grade_filter();
    register_plexus_fx_chroma_key_filter();
    register_plexus_fx_source_mirror();
    register_plexus_fx_retro_filter();
    register_plexus_fx_custom_shader_filter();
    blog(LOG_INFO, "[obs-plexus-fx] Loaded Plexus FX v1.0.0 (8 entries)");
    return true;
}

void obs_module_unload(void)
{
}
