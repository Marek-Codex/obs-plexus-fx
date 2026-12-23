#include "SdfEffectsFilter.hpp"
#include "FxCommon.hpp"
#include "fx_ffi.h"

#include <algorithm>
#include <atomic>
#include <mutex>

namespace {

using namespace plexus::fx;

constexpr const char *kSourceId = "plexus_fx_sdf_effects_filter";
constexpr const char *kPreset = "quick_preset";
constexpr const char *kOutlineEnabled = "outline_enabled";
constexpr const char *kOutlineWidth = "outline_width";
constexpr const char *kOutlineColor1 = "outline_color1";
constexpr const char *kGlowEnabled = "outer_glow_enabled";
constexpr const char *kGlowRadius = "outer_glow_radius";
constexpr const char *kGlowColor = "outer_glow_color";
constexpr const char *kShadowEnabled = "shadow_enabled";
constexpr const char *kShadowBlur = "shadow_blur";
constexpr const char *kExpandBounds = "expand_bounds";
constexpr const char *kShowAdvanced = "show_advanced";

constexpr const char *kOutlineAlign = "outline_align";
constexpr const char *kOutlineGradient = "outline_gradient";
constexpr const char *kOutlineColor2 = "outline_color2";
constexpr const char *kOutlineGradAngle = "outline_grad_angle";
constexpr const char *kOutlineOpacity = "outline_opacity";
constexpr const char *kGlowIntensity = "outer_glow_intensity";
constexpr const char *kInnerGlowEnabled = "inner_glow_enabled";
constexpr const char *kInnerGlowColor = "inner_glow_color";
constexpr const char *kInnerGlowRadius = "inner_glow_radius";
constexpr const char *kInnerGlowIntensity = "inner_glow_intensity";
constexpr const char *kShadowColor = "shadow_color";
constexpr const char *kShadowOffX = "shadow_offset_x";
constexpr const char *kShadowOffY = "shadow_offset_y";
constexpr const char *kShadowSpread = "shadow_spread";
constexpr const char *kShadowOpacity = "shadow_opacity";
constexpr const char *kAlphaThreshold = "alpha_threshold";
constexpr const char *kHalfRes = "half_res";

struct SdfSnapshot {
    FxSdfInput in{};
    uint32_t outlineColor1 = 0xFFFFFFFF;
    uint32_t outlineColor2 = 0xFFFF3CA0;
    bool outlineGradient = false;
    float outlineGradAngle = 45.0f;
    float outlineOpacity = 1.0f;
    uint32_t outerGlowColor = 0xFFFFA03C;
    float outerGlowIntensity = 0.85f;
    uint32_t innerGlowColor = 0xFFFFA03C;
    float innerGlowIntensity = 0.35f;
    uint32_t shadowColor = 0xFF000000;
    float shadowOpacity = 0.65f;
    float alphaThreshold = 0.5f;
};

struct SdfEffectsFilter {
    obs_source_t *source = nullptr;
    std::mutex configMutex;
    SdfSnapshot pending{};

    std::atomic<uint32_t> baseW{0};
    std::atomic<uint32_t> baseH{0};
    std::atomic<uint32_t> outW{0};
    std::atomic<uint32_t> outH{0};

    gs_effect_t *effect = nullptr;
    gs_texrender_t *input = nullptr;
    gs_texrender_t *jfaPing = nullptr;
    gs_texrender_t *jfaPong = nullptr;

    gs_eparam_t *pInput = nullptr;
    gs_eparam_t *pJfaTex = nullptr;
    gs_eparam_t *pInSize = nullptr;
    gs_eparam_t *pOutSize = nullptr;
    gs_eparam_t *pPadPx = nullptr;
    gs_eparam_t *pJfaTexel = nullptr;
    gs_eparam_t *pStepPx = nullptr;
    gs_eparam_t *pAlphaThr = nullptr;
    gs_eparam_t *pOutlineEn = nullptr;
    gs_eparam_t *pOutlineAlign = nullptr;
    gs_eparam_t *pOutlineW = nullptr;
    gs_eparam_t *pOutlineCol1 = nullptr;
    gs_eparam_t *pOutlineCol2 = nullptr;
    gs_eparam_t *pOutlineGrad = nullptr;
    gs_eparam_t *pOutlineAngle = nullptr;
    gs_eparam_t *pOuterEn = nullptr;
    gs_eparam_t *pOuterCol = nullptr;
    gs_eparam_t *pOuterRad = nullptr;
    gs_eparam_t *pInnerEn = nullptr;
    gs_eparam_t *pInnerCol = nullptr;
    gs_eparam_t *pInnerRad = nullptr;
    gs_eparam_t *pShadowEn = nullptr;
    gs_eparam_t *pShadowCol = nullptr;
    gs_eparam_t *pShadowOff = nullptr;
    gs_eparam_t *pShadowBlur = nullptr;
    gs_eparam_t *pShadowSpread = nullptr;
};

SdfSnapshot read_snapshot(obs_data_t *s)
{
    SdfSnapshot c;
    c.in.expand_bounds = obs_data_get_bool(s, kExpandBounds);
    c.in.half_res = obs_data_get_bool(s, kHalfRes);
    c.in.outline_enabled = obs_data_get_bool(s, kOutlineEnabled);
    c.in.outline_align = static_cast<int32_t>(std::clamp<long long>(obs_data_get_int(s, kOutlineAlign), 0, 2));
    c.in.outline_width = static_cast<float>(obs_data_get_double(s, kOutlineWidth));
    c.in.outer_glow_enabled = obs_data_get_bool(s, kGlowEnabled);
    c.in.outer_glow_radius = static_cast<float>(obs_data_get_double(s, kGlowRadius));
    c.in.inner_glow_enabled = obs_data_get_bool(s, kInnerGlowEnabled);
    c.in.inner_glow_radius = static_cast<float>(obs_data_get_double(s, kInnerGlowRadius));
    c.in.shadow_enabled = obs_data_get_bool(s, kShadowEnabled);
    c.in.shadow_offset_x = static_cast<float>(obs_data_get_double(s, kShadowOffX));
    c.in.shadow_offset_y = static_cast<float>(obs_data_get_double(s, kShadowOffY));
    c.in.shadow_blur = static_cast<float>(obs_data_get_double(s, kShadowBlur));
    c.in.shadow_spread = static_cast<float>(obs_data_get_double(s, kShadowSpread));

    c.outlineColor1 = static_cast<uint32_t>(obs_data_get_int(s, kOutlineColor1));
    c.outlineColor2 = static_cast<uint32_t>(obs_data_get_int(s, kOutlineColor2));
    c.outlineGradient = obs_data_get_bool(s, kOutlineGradient);
    c.outlineGradAngle = static_cast<float>(obs_data_get_double(s, kOutlineGradAngle));
    c.outlineOpacity = std::clamp(static_cast<float>(obs_data_get_double(s, kOutlineOpacity)) * 0.01f, 0.0f, 1.0f);
    c.outerGlowColor = static_cast<uint32_t>(obs_data_get_int(s, kGlowColor));
    c.outerGlowIntensity = std::clamp(static_cast<float>(obs_data_get_double(s, kGlowIntensity)) * 0.01f, 0.0f, 2.0f);
    c.innerGlowColor = static_cast<uint32_t>(obs_data_get_int(s, kInnerGlowColor));
    c.innerGlowIntensity = std::clamp(static_cast<float>(obs_data_get_double(s, kInnerGlowIntensity)) * 0.01f, 0.0f, 2.0f);
    c.shadowColor = static_cast<uint32_t>(obs_data_get_int(s, kShadowColor));
    c.shadowOpacity = std::clamp(static_cast<float>(obs_data_get_double(s, kShadowOpacity)) * 0.01f, 0.0f, 1.0f);
    c.alphaThreshold = std::clamp(static_cast<float>(obs_data_get_double(s, kAlphaThreshold)), 0.05f, 0.95f);
    return c;
}

void sdf_update(void *data, obs_data_t *s)
{
    auto *f = static_cast<SdfEffectsFilter *>(data);
    SdfSnapshot snap = read_snapshot(s);
    std::lock_guard<std::mutex> lk(f->configMutex);
    f->pending = snap;
}

void *sdf_create(obs_data_t *s, obs_source_t *source)
{
    auto *f = new SdfEffectsFilter();
    f->source = source;
    obs_enter_graphics();
    f->effect = load_effect_checked("shaders/sdf_effects.effect");
    if (f->effect) {
        auto *e = f->effect;
        f->pInput = gs_effect_get_param_by_name(e, "fx_input");
        f->pJfaTex = gs_effect_get_param_by_name(e, "jfa_tex");
        f->pInSize = gs_effect_get_param_by_name(e, "in_size");
        f->pOutSize = gs_effect_get_param_by_name(e, "out_size");
        f->pPadPx = gs_effect_get_param_by_name(e, "pad_px");
        f->pJfaTexel = gs_effect_get_param_by_name(e, "jfa_texel_size");
        f->pStepPx = gs_effect_get_param_by_name(e, "step_px");
        f->pAlphaThr = gs_effect_get_param_by_name(e, "alpha_threshold");
        f->pOutlineEn = gs_effect_get_param_by_name(e, "outline_enabled");
        f->pOutlineAlign = gs_effect_get_param_by_name(e, "outline_align");
        f->pOutlineW = gs_effect_get_param_by_name(e, "outline_width");
        f->pOutlineCol1 = gs_effect_get_param_by_name(e, "outline_color1");
        f->pOutlineCol2 = gs_effect_get_param_by_name(e, "outline_color2");
        f->pOutlineGrad = gs_effect_get_param_by_name(e, "outline_gradient");
        f->pOutlineAngle = gs_effect_get_param_by_name(e, "outline_grad_angle");
        f->pOuterEn = gs_effect_get_param_by_name(e, "outer_glow_enabled");
        f->pOuterCol = gs_effect_get_param_by_name(e, "outer_glow_color");
        f->pOuterRad = gs_effect_get_param_by_name(e, "outer_glow_radius");
        f->pInnerEn = gs_effect_get_param_by_name(e, "inner_glow_enabled");
        f->pInnerCol = gs_effect_get_param_by_name(e, "inner_glow_color");
        f->pInnerRad = gs_effect_get_param_by_name(e, "inner_glow_radius");
        f->pShadowEn = gs_effect_get_param_by_name(e, "shadow_enabled");
        f->pShadowCol = gs_effect_get_param_by_name(e, "shadow_color");
        f->pShadowOff = gs_effect_get_param_by_name(e, "shadow_offset_px");
        f->pShadowBlur = gs_effect_get_param_by_name(e, "shadow_blur_px");
        f->pShadowSpread = gs_effect_get_param_by_name(e, "shadow_spread_px");
    }
    obs_leave_graphics();
    sdf_update(f, s);
    return f;
}

void sdf_destroy(void *data)
{
    auto *f = static_cast<SdfEffectsFilter *>(data);
    obs_enter_graphics();
    gs_effect_destroy(f->effect);
    destroy_target(f->input);
    destroy_target(f->jfaPing);
    destroy_target(f->jfaPong);
    obs_leave_graphics();
    delete f;
}

void sdf_defaults(obs_data_t *s)
{
    obs_data_set_default_int(s, kPreset, 0);
    obs_data_set_default_bool(s, kOutlineEnabled, true);
    obs_data_set_default_int(s, kOutlineAlign, 0);
    obs_data_set_default_double(s, kOutlineWidth, 3.0);
    obs_data_set_default_int(s, kOutlineColor1, argb_to_obs_abgr(0xFF3CA0FF));
    obs_data_set_default_int(s, kOutlineColor2, argb_to_obs_abgr(0xFFA03CFF));
    obs_data_set_default_bool(s, kOutlineGradient, false);
    obs_data_set_default_double(s, kOutlineGradAngle, 45.0);
    obs_data_set_default_double(s, kOutlineOpacity, 100.0);

    obs_data_set_default_bool(s, kGlowEnabled, false);
    obs_data_set_default_int(s, kGlowColor, argb_to_obs_abgr(0xFF3CA0FF));
    obs_data_set_default_double(s, kGlowRadius, 28.0);
    obs_data_set_default_double(s, kGlowIntensity, 85.0);

    obs_data_set_default_bool(s, kInnerGlowEnabled, false);
    obs_data_set_default_int(s, kInnerGlowColor, argb_to_obs_abgr(0xFF3CA0FF));
    obs_data_set_default_double(s, kInnerGlowRadius, 12.0);
    obs_data_set_default_double(s, kInnerGlowIntensity, 40.0);

    obs_data_set_default_bool(s, kShadowEnabled, true);
    obs_data_set_default_int(s, kShadowColor, argb_to_obs_abgr(0xFF000000));
    obs_data_set_default_double(s, kShadowOffX, 0.0);
    obs_data_set_default_double(s, kShadowOffY, 8.0);
    obs_data_set_default_double(s, kShadowBlur, 22.0);
    obs_data_set_default_double(s, kShadowSpread, 0.0);
    obs_data_set_default_double(s, kShadowOpacity, 55.0);

    obs_data_set_default_bool(s, kExpandBounds, true);
    obs_data_set_default_double(s, kAlphaThreshold, 0.5);
    obs_data_set_default_bool(s, kHalfRes, false);
    obs_data_set_default_bool(s, kShowAdvanced, false);
}

void update_visibility(obs_properties_t *props, obs_data_t *s)
{
    const bool showAdv = obs_data_get_bool(s, kShowAdvanced);
    if (obs_property_t *p = obs_properties_get(props, "advanced_group"))
        obs_property_set_visible(p, showAdv);
}

bool on_preset_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    const uint32_t id = static_cast<uint32_t>(obs_data_get_int(s, kPreset));
    if (id == 0)
        return false;
    FxSdfPreset p{};
    if (!fx_sdf_get_preset(id, &p))
        return false;
    obs_data_set_bool(s, kOutlineEnabled, p.outline_enabled);
    obs_data_set_int(s, kOutlineAlign, p.outline_align);
    obs_data_set_double(s, kOutlineWidth, p.outline_width);
    obs_data_set_int(s, kOutlineColor1, argb_to_obs_abgr(p.outline_color1_argb));
    obs_data_set_int(s, kOutlineColor2, argb_to_obs_abgr(p.outline_color2_argb));
    obs_data_set_bool(s, kOutlineGradient, p.outline_gradient);
    obs_data_set_double(s, kOutlineGradAngle, p.outline_grad_angle);
    obs_data_set_double(s, kOutlineOpacity, p.outline_opacity);
    obs_data_set_bool(s, kGlowEnabled, p.outer_glow_enabled);
    obs_data_set_int(s, kGlowColor, argb_to_obs_abgr(p.outer_glow_color_argb));
    obs_data_set_double(s, kGlowRadius, p.outer_glow_radius);
    obs_data_set_double(s, kGlowIntensity, p.outer_glow_intensity);
    obs_data_set_bool(s, kInnerGlowEnabled, p.inner_glow_enabled);
    obs_data_set_int(s, kInnerGlowColor, argb_to_obs_abgr(p.inner_glow_color_argb));
    obs_data_set_double(s, kInnerGlowRadius, p.inner_glow_radius);
    obs_data_set_double(s, kInnerGlowIntensity, p.inner_glow_intensity);
    obs_data_set_bool(s, kShadowEnabled, p.shadow_enabled);
    obs_data_set_int(s, kShadowColor, argb_to_obs_abgr(p.shadow_color_argb));
    obs_data_set_double(s, kShadowOffX, p.shadow_offset_x);
    obs_data_set_double(s, kShadowOffY, p.shadow_offset_y);
    obs_data_set_double(s, kShadowBlur, p.shadow_blur);
    obs_data_set_double(s, kShadowSpread, p.shadow_spread);
    obs_data_set_double(s, kShadowOpacity, p.shadow_opacity);
    obs_data_set_bool(s, kExpandBounds, p.expand_bounds);
    update_visibility(props, s);
    return true;
}

bool on_vis_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    update_visibility(props, s);
    return true;
}

obs_properties_t *sdf_properties(void *)
{
    obs_properties_t *props = obs_properties_create();
    obs_property_t *preset = obs_properties_add_list(props, kPreset, obs_module_text("Common.Preset"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Common.Preset.Custom"), 0);
    obs_property_list_add_int(preset, obs_module_text("Sdf.Preset.WhiteBorder"), 1);
    obs_property_list_add_int(preset, obs_module_text("Sdf.Preset.PlexusCyanGlow"), 2);
    obs_property_list_add_int(preset, obs_module_text("Sdf.Preset.SoftShadow"), 3);
    obs_property_list_add_int(preset, obs_module_text("Sdf.Preset.Sticker"), 4);
    obs_property_list_add_int(preset, obs_module_text("Sdf.Preset.CyberNeon"), 5);
    obs_property_list_add_int(preset, obs_module_text("Sdf.Preset.InnerRim"), 6);
    obs_property_set_modified_callback(preset, on_preset_changed);

    obs_properties_add_bool(props, kOutlineEnabled, obs_module_text("Sdf.Outline.Enabled"));
    obs_properties_add_float_slider(props, kOutlineWidth, obs_module_text("Sdf.Outline.Width"), 0.0, 64.0, 0.5);
    obs_properties_add_color(props, kOutlineColor1, obs_module_text("Sdf.Outline.Color"));
    obs_properties_add_bool(props, kGlowEnabled, obs_module_text("Sdf.OuterGlow.Enabled"));
    obs_properties_add_float_slider(props, kGlowRadius, obs_module_text("Sdf.OuterGlow.Radius"), 0.0, 140.0, 1.0);
    obs_properties_add_color(props, kGlowColor, obs_module_text("Sdf.OuterGlow.Color"));
    obs_properties_add_bool(props, kShadowEnabled, obs_module_text("Sdf.Shadow.Enabled"));
    obs_properties_add_float_slider(props, kShadowBlur, obs_module_text("Sdf.Shadow.Blur"), 0.0, 140.0, 1.0);
    obs_properties_add_bool(props, kExpandBounds, obs_module_text("Sdf.ExpandBounds"));

    obs_property_t *showAdv = obs_properties_add_bool(props, kShowAdvanced,
                                                      obs_module_text("Common.ShowAdvanced"));
    obs_property_set_modified_callback(showAdv, on_vis_changed);

    obs_properties_t *adv = obs_properties_create();
    obs_property_t *al = obs_properties_add_list(adv, kOutlineAlign, obs_module_text("Sdf.Outline.Align"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(al, obs_module_text("Sdf.Outline.Outside"), 0);
    obs_property_list_add_int(al, obs_module_text("Sdf.Outline.Center"), 1);
    obs_property_list_add_int(al, obs_module_text("Sdf.Outline.Inside"), 2);
    obs_properties_add_bool(adv, kOutlineGradient, obs_module_text("Sdf.Outline.Gradient"));
    obs_properties_add_color(adv, kOutlineColor2, obs_module_text("Sdf.Outline.Color2"));
    obs_properties_add_float_slider(adv, kOutlineGradAngle, obs_module_text("Sdf.Outline.GradAngle"), -180.0, 180.0, 1.0);
    obs_properties_add_float_slider(adv, kOutlineOpacity, obs_module_text("Sdf.Outline.Opacity"), 0.0, 100.0, 1.0);

    obs_properties_add_float_slider(adv, kGlowIntensity, obs_module_text("Sdf.OuterGlow.Intensity"), 0.0, 200.0, 1.0);
    obs_properties_add_bool(adv, kInnerGlowEnabled, obs_module_text("Sdf.InnerGlow.Enabled"));
    obs_properties_add_color(adv, kInnerGlowColor, obs_module_text("Sdf.InnerGlow.Color"));
    obs_properties_add_float_slider(adv, kInnerGlowRadius, obs_module_text("Sdf.InnerGlow.Radius"), 0.0, 120.0, 1.0);
    obs_properties_add_float_slider(adv, kInnerGlowIntensity, obs_module_text("Sdf.InnerGlow.Intensity"), 0.0, 200.0, 1.0);

    obs_properties_add_color(adv, kShadowColor, obs_module_text("Sdf.Shadow.Color"));
    obs_properties_add_float_slider(adv, kShadowOffX, obs_module_text("Sdf.Shadow.OffsetX"), -150.0, 150.0, 1.0);
    obs_properties_add_float_slider(adv, kShadowOffY, obs_module_text("Sdf.Shadow.OffsetY"), -150.0, 150.0, 1.0);
    obs_properties_add_float_slider(adv, kShadowSpread, obs_module_text("Sdf.Shadow.Spread"), -32.0, 48.0, 0.5);
    obs_properties_add_float_slider(adv, kShadowOpacity, obs_module_text("Sdf.Shadow.Opacity"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kAlphaThreshold, obs_module_text("Sdf.AlphaThreshold"), 0.05, 0.95, 0.01);
    obs_properties_add_bool(adv, kHalfRes, obs_module_text("Sdf.HalfRes"));

    obs_properties_add_group(props, "advanced_group", obs_module_text("Common.AdvancedGroup"),
                             OBS_GROUP_NORMAL, adv);
    return props;
}

void sdf_tick(void *data, float)
{
    auto *f = static_cast<SdfEffectsFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t w = target ? obs_source_get_base_width(target) : 0;
    const uint32_t h = target ? obs_source_get_base_height(target) : 0;
    f->baseW.store(w, std::memory_order_relaxed);
    f->baseH.store(h, std::memory_order_relaxed);

    if (w == 0 || h == 0) {
        f->outW.store(0, std::memory_order_relaxed);
        f->outH.store(0, std::memory_order_relaxed);
        return;
    }

    SdfSnapshot c;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        c = f->pending;
    }
    c.in.base_width = w;
    c.in.base_height = h;
    FxSdfPlan plan{};
    if (fx_plan_sdf(&c.in, &plan) && plan.active) {
        f->outW.store(plan.out_width, std::memory_order_relaxed);
        f->outH.store(plan.out_height, std::memory_order_relaxed);
    } else {
        f->outW.store(w, std::memory_order_relaxed);
        f->outH.store(h, std::memory_order_relaxed);
    }
}

uint32_t sdf_get_width(void *data)
{
    auto *f = static_cast<SdfEffectsFilter *>(data);
    return f->outW.load(std::memory_order_relaxed);
}

uint32_t sdf_get_height(void *data)
{
    auto *f = static_cast<SdfEffectsFilter *>(data);
    return f->outH.load(std::memory_order_relaxed);
}

enum gs_color_space sdf_get_color_space(void *data, size_t count,
                                        const enum gs_color_space *preferred)
{
    auto *f = static_cast<SdfEffectsFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void sdf_render(void *data, gs_effect_t *)
{
    auto *f = static_cast<SdfEffectsFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t bw = target ? obs_source_get_base_width(target) : 0;
    const uint32_t bh = target ? obs_source_get_base_height(target) : 0;
    f->baseW.store(bw, std::memory_order_relaxed);
    f->baseH.store(bh, std::memory_order_relaxed);

    if (bw == 0 || bh == 0 || !f->effect) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    SdfSnapshot c;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        c = f->pending;
    }
    c.in.base_width = bw;
    c.in.base_height = bh;
    FxSdfPlan plan{};
    if (!fx_plan_sdf(&c.in, &plan) || !plan.active) {
        f->outW.store(bw, std::memory_order_relaxed);
        f->outH.store(bh, std::memory_order_relaxed);
        obs_source_skip_video_filter(f->source);
        return;
    }

    f->outW.store(plan.out_width, std::memory_order_relaxed);
    f->outH.store(plan.out_height, std::memory_order_relaxed);

    const enum gs_color_format fmt = pick_target_format(sdf_get_color_space(f, 0, nullptr));
    if (!capture_filter_input(f->source, f->input, bw, bh, fmt))
        return;
    gs_texture_t *srcTex = gs_texrender_get_texture(f->input);
    if (!srcTex)
        return;

    vec2 inSize = {static_cast<float>(bw), static_cast<float>(bh)};
    vec2 outSize = {static_cast<float>(plan.out_width), static_cast<float>(plan.out_height)};
    vec2 padPx = {static_cast<float>(plan.pad_x), static_cast<float>(plan.pad_y)};
    vec2 jfaTexel = {1.0f / static_cast<float>(plan.jfa_width),
                     1.0f / static_cast<float>(plan.jfa_height)};

    vec4 oc1 = obs_abgr_to_vec4_with_alpha(c.outlineColor1, c.outlineOpacity);
    vec4 oc2 = obs_abgr_to_vec4_with_alpha(c.outlineColor2, c.outlineOpacity);
    vec4 ogc = obs_abgr_to_vec4_with_alpha(c.outerGlowColor, c.outerGlowIntensity);
    vec4 igc = obs_abgr_to_vec4_with_alpha(c.innerGlowColor, c.innerGlowIntensity);
    vec4 shc = obs_abgr_to_vec4_with_alpha(c.shadowColor, c.shadowOpacity);
    vec2 shOff = {c.in.shadow_offset_x, c.in.shadow_offset_y};
    constexpr float kDegToRad = 0.01745329251994329577f;

    // Note: terminating call of gs_effect_loop() clears all effect params in libobs,
    // so re-bind all uniforms before every pass!
    auto bind_params = [&](gs_texture_t *jfaTex, float stepPx) {
        gs_effect_set_texture(f->pInput, srcTex);
        gs_effect_set_texture(f->pJfaTex, jfaTex);
        gs_effect_set_vec2(f->pInSize, &inSize);
        gs_effect_set_vec2(f->pOutSize, &outSize);
        gs_effect_set_vec2(f->pPadPx, &padPx);
        gs_effect_set_vec2(f->pJfaTexel, &jfaTexel);
        gs_effect_set_float(f->pStepPx, stepPx);
        gs_effect_set_float(f->pAlphaThr, c.alphaThreshold);
        gs_effect_set_int(f->pOutlineEn, c.in.outline_enabled ? 1 : 0);
        gs_effect_set_int(f->pOutlineAlign, c.in.outline_align);
        gs_effect_set_float(f->pOutlineW, c.in.outline_width);
        gs_effect_set_vec4(f->pOutlineCol1, &oc1);
        gs_effect_set_vec4(f->pOutlineCol2, &oc2);
        gs_effect_set_int(f->pOutlineGrad, c.outlineGradient ? 1 : 0);
        gs_effect_set_float(f->pOutlineAngle, c.outlineGradAngle * kDegToRad);
        gs_effect_set_int(f->pOuterEn, c.in.outer_glow_enabled ? 1 : 0);
        gs_effect_set_vec4(f->pOuterCol, &ogc);
        gs_effect_set_float(f->pOuterRad, c.in.outer_glow_radius);
        gs_effect_set_int(f->pInnerEn, c.in.inner_glow_enabled ? 1 : 0);
        gs_effect_set_vec4(f->pInnerCol, &igc);
        gs_effect_set_float(f->pInnerRad, c.in.inner_glow_radius);
        gs_effect_set_int(f->pShadowEn, c.in.shadow_enabled ? 1 : 0);
        gs_effect_set_vec4(f->pShadowCol, &shc);
        gs_effect_set_vec2(f->pShadowOff, &shOff);
        gs_effect_set_float(f->pShadowBlur, c.in.shadow_blur);
        gs_effect_set_float(f->pShadowSpread, c.in.shadow_spread);
    };

    // 1) JFA seed initialization (GS_RGBA16F stores exact UV coords)
    bind_params(srcTex, 1.0f);
    if (!render_effect_pass(f->jfaPing, srcTex, f->effect, "JfaInit",
                            plan.jfa_width, plan.jfa_height, GS_RGBA16F)) {
        return;
    }
    gs_texture_t *curJfa = gs_texrender_get_texture(f->jfaPing);

    // 2) 1+JFA ping-pong distance propagation
    for (int i = 0; i < plan.step_count; ++i) {
        gs_texrender_t *&dst = (curJfa == gs_texrender_get_texture(f->jfaPing)) ? f->jfaPong : f->jfaPing;
        bind_params(curJfa, plan.steps[i]);
        if (!render_effect_pass(dst, curJfa, f->effect, "JfaStep",
                                plan.jfa_width, plan.jfa_height, GS_RGBA16F)) {
            return;
        }
        curJfa = gs_texrender_get_texture(dst);
    }

    // 3) Final premultiplied composite directly to OBS output
    bind_params(curJfa, 1.0f);
    while (gs_effect_loop(f->effect, "SdfComposite"))
        gs_draw_sprite(srcTex, 0, plan.out_width, plan.out_height);
}

} // namespace

void register_plexus_fx_sdf_effects_filter()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("Sdf.Name"); };
    info.create = sdf_create;
    info.destroy = sdf_destroy;
    info.update = sdf_update;
    info.get_defaults = sdf_defaults;
    info.get_properties = sdf_properties;
    info.video_tick = sdf_tick;
    info.video_render = sdf_render;
    info.get_width = sdf_get_width;
    info.get_height = sdf_get_height;
    info.video_get_color_space = sdf_get_color_space;
    obs_register_source(&info);
}
