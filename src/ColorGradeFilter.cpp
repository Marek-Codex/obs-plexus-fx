#include "ColorGradeFilter.hpp"
#include "FxCommon.hpp"
#include "fx_ffi.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>

namespace {

using namespace plexus::fx;

constexpr const char *kSourceId = "plexus_fx_color_grade_filter";
constexpr const char *kPreset = "quick_preset";
constexpr const char *kExposure = "exposure_ev";
constexpr const char *kContrast = "contrast";
constexpr const char *kTemp = "temperature";
constexpr const char *kTint = "tint";
constexpr const char *kVibrance = "vibrance";
constexpr const char *kSaturation = "saturation";
constexpr const char *kVignette = "vignette";
constexpr const char *kShowAdvanced = "show_advanced";

constexpr const char *kHighlights = "highlights";
constexpr const char *kShadows = "shadows";
constexpr const char *kSharpen = "sharpen";
constexpr const char *kRolloff = "highlight_rolloff";
constexpr const char *kSkinProtect = "skin_protect";
constexpr const char *kLiftR = "lift_r";
constexpr const char *kLiftG = "lift_g";
constexpr const char *kLiftB = "lift_b";
constexpr const char *kGammaR = "gamma_r";
constexpr const char *kGammaG = "gamma_g";
constexpr const char *kGammaB = "gamma_b";
constexpr const char *kGainR = "gain_r";
constexpr const char *kGainG = "gain_g";
constexpr const char *kGainB = "gain_b";
constexpr const char *kSplitShadow = "split_shadow_color";
constexpr const char *kSplitHighlight = "split_highlight_color";
constexpr const char *kSplitStrength = "split_strength";
constexpr const char *kLutPath = "lut_path";
constexpr const char *kLutStrength = "lut_strength";
constexpr const char *kMix = "mix";

struct GradeSnapshot {
    FxColorGradeInput in{};
    std::string lutPath;
};

struct ColorGradeFilter {
    obs_source_t *source = nullptr;
    std::mutex configMutex;
    GradeSnapshot pending{};
    bool lutDirty = false;
    std::string desiredLutPath;

    std::atomic<uint32_t> width{0};
    std::atomic<uint32_t> height{0};

    // Graphics-thread-only LUT texture state
    gs_texture_t *lutTex = nullptr;
    uint32_t lutSize = 0;
    vec4 lutDomainMin = {0.0f, 0.0f, 0.0f, 0.0f};
    vec4 lutDomainMax = {1.0f, 1.0f, 1.0f, 1.0f};
    std::string loadedLutPath;

    gs_effect_t *effect = nullptr;
    gs_texrender_t *input = nullptr;

    gs_eparam_t *pInput = nullptr;
    gs_eparam_t *pLutTex = nullptr;
    gs_eparam_t *pFrameSize = nullptr;
    gs_eparam_t *pExposure = nullptr;
    gs_eparam_t *pContrast = nullptr;
    gs_eparam_t *pHighlights = nullptr;
    gs_eparam_t *pShadows = nullptr;
    gs_eparam_t *pWb0 = nullptr;
    gs_eparam_t *pWb1 = nullptr;
    gs_eparam_t *pWb2 = nullptr;
    gs_eparam_t *pVibrance = nullptr;
    gs_eparam_t *pSaturation = nullptr;
    gs_eparam_t *pVignette = nullptr;
    gs_eparam_t *pSharpen = nullptr;
    gs_eparam_t *pRolloff = nullptr;
    gs_eparam_t *pLift = nullptr;
    gs_eparam_t *pInvGamma = nullptr;
    gs_eparam_t *pGain = nullptr;
    gs_eparam_t *pSplitShadow = nullptr;
    gs_eparam_t *pSplitHighlight = nullptr;
    gs_eparam_t *pSplitStrength = nullptr;
    gs_eparam_t *pSkinProtect = nullptr;
    gs_eparam_t *pMix = nullptr;
    gs_eparam_t *pLutEnabled = nullptr;
    gs_eparam_t *pLutSize = nullptr;
    gs_eparam_t *pLutStrength = nullptr;
    gs_eparam_t *pLutMin = nullptr;
    gs_eparam_t *pLutMax = nullptr;
};

GradeSnapshot read_snapshot(obs_data_t *s)
{
    GradeSnapshot c;
    c.in.exposure_ev = static_cast<float>(obs_data_get_double(s, kExposure));
    c.in.contrast = static_cast<float>(obs_data_get_double(s, kContrast));
    c.in.highlights = static_cast<float>(obs_data_get_double(s, kHighlights));
    c.in.shadows = static_cast<float>(obs_data_get_double(s, kShadows));
    c.in.temperature = static_cast<float>(obs_data_get_double(s, kTemp));
    c.in.tint = static_cast<float>(obs_data_get_double(s, kTint));
    c.in.vibrance = static_cast<float>(obs_data_get_double(s, kVibrance));
    c.in.saturation = static_cast<float>(obs_data_get_double(s, kSaturation));
    c.in.vignette = static_cast<float>(obs_data_get_double(s, kVignette));
    c.in.sharpen = static_cast<float>(obs_data_get_double(s, kSharpen));
    c.in.highlight_rolloff = static_cast<float>(obs_data_get_double(s, kRolloff));
    c.in.lift_rgb[0] = static_cast<float>(obs_data_get_double(s, kLiftR));
    c.in.lift_rgb[1] = static_cast<float>(obs_data_get_double(s, kLiftG));
    c.in.lift_rgb[2] = static_cast<float>(obs_data_get_double(s, kLiftB));
    c.in.gamma_rgb[0] = static_cast<float>(obs_data_get_double(s, kGammaR));
    c.in.gamma_rgb[1] = static_cast<float>(obs_data_get_double(s, kGammaG));
    c.in.gamma_rgb[2] = static_cast<float>(obs_data_get_double(s, kGammaB));
    c.in.gain_rgb[0] = static_cast<float>(obs_data_get_double(s, kGainR));
    c.in.gain_rgb[1] = static_cast<float>(obs_data_get_double(s, kGainG));
    c.in.gain_rgb[2] = static_cast<float>(obs_data_get_double(s, kGainB));
    obs_abgr_to_rgb_floats(static_cast<uint32_t>(obs_data_get_int(s, kSplitShadow)),
                           c.in.split_shadow_rgb);
    obs_abgr_to_rgb_floats(static_cast<uint32_t>(obs_data_get_int(s, kSplitHighlight)),
                           c.in.split_highlight_rgb);
    c.in.split_strength = static_cast<float>(obs_data_get_double(s, kSplitStrength));
    c.in.skin_protect = obs_data_get_bool(s, kSkinProtect);
    const char *lp = obs_data_get_string(s, kLutPath);
    c.lutPath = lp ? lp : "";
    c.in.lut_active = !c.lutPath.empty();
    c.in.lut_strength = static_cast<float>(obs_data_get_double(s, kLutStrength));
    c.in.mix = static_cast<float>(obs_data_get_double(s, kMix));
    return c;
}

void cg_update(void *data, obs_data_t *s)
{
    auto *f = static_cast<ColorGradeFilter *>(data);
    GradeSnapshot snap = read_snapshot(s);
    std::lock_guard<std::mutex> lk(f->configMutex);
    if (snap.lutPath != f->desiredLutPath) {
        f->desiredLutPath = snap.lutPath;
        f->lutDirty = true;
    }
    f->pending = std::move(snap);
}

void *cg_create(obs_data_t *s, obs_source_t *source)
{
    auto *f = new ColorGradeFilter();
    f->source = source;
    obs_enter_graphics();
    f->effect = load_effect_checked("shaders/color_grade.effect");
    if (f->effect) {
        auto *e = f->effect;
        f->pInput = gs_effect_get_param_by_name(e, "fx_input");
        f->pLutTex = gs_effect_get_param_by_name(e, "lut_tex");
        f->pFrameSize = gs_effect_get_param_by_name(e, "frame_size");
        f->pExposure = gs_effect_get_param_by_name(e, "exposure_gain");
        f->pContrast = gs_effect_get_param_by_name(e, "contrast_amount");
        f->pHighlights = gs_effect_get_param_by_name(e, "highlights_amount");
        f->pShadows = gs_effect_get_param_by_name(e, "shadows_amount");
        f->pWb0 = gs_effect_get_param_by_name(e, "wb_row0");
        f->pWb1 = gs_effect_get_param_by_name(e, "wb_row1");
        f->pWb2 = gs_effect_get_param_by_name(e, "wb_row2");
        f->pVibrance = gs_effect_get_param_by_name(e, "vibrance_amount");
        f->pSaturation = gs_effect_get_param_by_name(e, "saturation_gain");
        f->pVignette = gs_effect_get_param_by_name(e, "vignette_amount");
        f->pSharpen = gs_effect_get_param_by_name(e, "sharpen_amount");
        f->pRolloff = gs_effect_get_param_by_name(e, "rolloff_amount");
        f->pLift = gs_effect_get_param_by_name(e, "lift_val");
        f->pInvGamma = gs_effect_get_param_by_name(e, "inv_gamma_val");
        f->pGain = gs_effect_get_param_by_name(e, "gain_val");
        f->pSplitShadow = gs_effect_get_param_by_name(e, "split_shadow");
        f->pSplitHighlight = gs_effect_get_param_by_name(e, "split_highlight");
        f->pSplitStrength = gs_effect_get_param_by_name(e, "split_strength");
        f->pSkinProtect = gs_effect_get_param_by_name(e, "skin_protect");
        f->pMix = gs_effect_get_param_by_name(e, "mix_amount");
        f->pLutEnabled = gs_effect_get_param_by_name(e, "lut_enabled");
        f->pLutSize = gs_effect_get_param_by_name(e, "lut_size");
        f->pLutStrength = gs_effect_get_param_by_name(e, "lut_strength");
        f->pLutMin = gs_effect_get_param_by_name(e, "lut_domain_min");
        f->pLutMax = gs_effect_get_param_by_name(e, "lut_domain_max");
    }
    obs_leave_graphics();
    cg_update(f, s);
    return f;
}

void cg_destroy(void *data)
{
    auto *f = static_cast<ColorGradeFilter *>(data);
    obs_enter_graphics();
    if (f->lutTex) {
        gs_texture_destroy(f->lutTex);
        f->lutTex = nullptr;
    }
    gs_effect_destroy(f->effect);
    destroy_target(f->input);
    obs_leave_graphics();
    delete f;
}

void sync_lut_on_gfx(ColorGradeFilter *f)
{
    bool dirty = false;
    std::string desired;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        if (!f->lutDirty)
            return;
        dirty = true;
        desired = f->desiredLutPath;
        f->lutDirty = false;
    }
    if (!dirty || desired == f->loadedLutPath)
        return;

    if (f->lutTex) {
        gs_texture_destroy(f->lutTex);
        f->lutTex = nullptr;
        f->lutSize = 0;
    }
    f->loadedLutPath = desired;
    if (desired.empty())
        return;

    FxLutBuffer *buf = fx_lut_load(desired.c_str());
    if (!buf) {
        blog(LOG_WARNING, "[obs-plexus-fx] Failed to load .cube LUT: %s", desired.c_str());
        return;
    }
    const uint32_t lw = fx_lut_width(buf);
    const uint32_t lh = fx_lut_height(buf);
    const uint32_t lsz = fx_lut_size(buf);
    const float *dmin = fx_lut_domain_min(buf);
    const float *dmax = fx_lut_domain_max(buf);
    const auto *raw = reinterpret_cast<const uint8_t *>(fx_lut_pixels_ptr(buf));

    if (lw > 0 && lh > 0 && raw) {
        f->lutTex = gs_texture_create(lw, lh, GS_RGBA32F, 1, &raw, 0);
        if (f->lutTex) {
            f->lutSize = lsz;
            if (dmin)
                f->lutDomainMin = {dmin[0], dmin[1], dmin[2], 0.0f};
            if (dmax)
                f->lutDomainMax = {dmax[0], dmax[1], dmax[2], 0.0f};
        }
    }
    fx_lut_free(buf);
}

void cg_defaults(obs_data_t *s)
{
    obs_data_set_default_int(s, kPreset, 0);
    obs_data_set_default_double(s, kExposure, 0.0);
    obs_data_set_default_double(s, kContrast, 0.0);
    obs_data_set_default_double(s, kHighlights, 0.0);
    obs_data_set_default_double(s, kShadows, 0.0);
    obs_data_set_default_double(s, kTemp, 0.0);
    obs_data_set_default_double(s, kTint, 0.0);
    obs_data_set_default_double(s, kVibrance, 0.0);
    obs_data_set_default_double(s, kSaturation, 0.0);
    obs_data_set_default_double(s, kVignette, 0.0);
    obs_data_set_default_double(s, kSharpen, 0.0);
    obs_data_set_default_double(s, kRolloff, 0.0);
    obs_data_set_default_bool(s, kSkinProtect, true);
    obs_data_set_default_double(s, kLiftR, 0.0);
    obs_data_set_default_double(s, kLiftG, 0.0);
    obs_data_set_default_double(s, kLiftB, 0.0);
    obs_data_set_default_double(s, kGammaR, 1.0);
    obs_data_set_default_double(s, kGammaG, 1.0);
    obs_data_set_default_double(s, kGammaB, 1.0);
    obs_data_set_default_double(s, kGainR, 1.0);
    obs_data_set_default_double(s, kGainG, 1.0);
    obs_data_set_default_double(s, kGainB, 1.0);
    obs_data_set_default_int(s, kSplitShadow, argb_to_obs_abgr(0xFF808080));
    obs_data_set_default_int(s, kSplitHighlight, argb_to_obs_abgr(0xFF808080));
    obs_data_set_default_double(s, kSplitStrength, 0.0);
    obs_data_set_default_double(s, kLutStrength, 100.0);
    obs_data_set_default_double(s, kMix, 100.0);
    obs_data_set_default_bool(s, kShowAdvanced, false);
}

void update_visibility(obs_properties_t *props, obs_data_t *s)
{
    if (obs_property_t *p = obs_properties_get(props, "advanced_group"))
        obs_property_set_visible(p, obs_data_get_bool(s, kShowAdvanced));
}

bool on_preset_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    const uint32_t id = static_cast<uint32_t>(obs_data_get_int(s, kPreset));
    if (id == 0)
        return false;
    FxColorGradePreset p{};
    if (!fx_color_grade_get_preset(id, &p))
        return false;
    obs_data_set_double(s, kExposure, p.exposure_ev);
    obs_data_set_double(s, kContrast, p.contrast);
    obs_data_set_double(s, kHighlights, p.highlights);
    obs_data_set_double(s, kShadows, p.shadows);
    obs_data_set_double(s, kTemp, p.temperature);
    obs_data_set_double(s, kTint, p.tint);
    obs_data_set_double(s, kVibrance, p.vibrance);
    obs_data_set_double(s, kSaturation, p.saturation);
    obs_data_set_double(s, kVignette, p.vignette);
    obs_data_set_double(s, kSharpen, p.sharpen);
    obs_data_set_double(s, kRolloff, p.highlight_rolloff);
    obs_data_set_double(s, kLiftR, p.lift_rgb[0]);
    obs_data_set_double(s, kLiftG, p.lift_rgb[1]);
    obs_data_set_double(s, kLiftB, p.lift_rgb[2]);
    obs_data_set_double(s, kGammaR, p.gamma_rgb[0]);
    obs_data_set_double(s, kGammaG, p.gamma_rgb[1]);
    obs_data_set_double(s, kGammaB, p.gamma_rgb[2]);
    obs_data_set_double(s, kGainR, p.gain_rgb[0]);
    obs_data_set_double(s, kGainG, p.gain_rgb[1]);
    obs_data_set_double(s, kGainB, p.gain_rgb[2]);
    obs_data_set_int(s, kSplitShadow, argb_to_obs_abgr(p.split_shadow_argb));
    obs_data_set_int(s, kSplitHighlight, argb_to_obs_abgr(p.split_highlight_argb));
    obs_data_set_double(s, kSplitStrength, p.split_strength);
    obs_data_set_bool(s, kSkinProtect, p.skin_protect);
    update_visibility(props, s);
    return true;
}

bool on_vis_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    update_visibility(props, s);
    return true;
}

obs_properties_t *cg_properties(void *)
{
    obs_properties_t *props = obs_properties_create();
    obs_property_t *preset = obs_properties_add_list(props, kPreset, obs_module_text("Common.Preset"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Common.Preset.Custom"), 0);
    obs_property_list_add_int(preset, obs_module_text("Grade.Preset.CleanStudio"), 1);
    obs_property_list_add_int(preset, obs_module_text("Grade.Preset.WarmBroadcast"), 2);
    obs_property_list_add_int(preset, obs_module_text("Grade.Preset.PlexusCyber"), 3);
    obs_property_list_add_int(preset, obs_module_text("Grade.Preset.FilmicCinema"), 4);
    obs_property_list_add_int(preset, obs_module_text("Grade.Preset.PunchyGame"), 5);
    obs_property_list_add_int(preset, obs_module_text("Grade.Preset.NoirBW"), 6);
    obs_property_list_add_int(preset, obs_module_text("Grade.Preset.CrispWebcam"), 7);
    obs_property_set_modified_callback(preset, on_preset_changed);

    obs_properties_add_float_slider(props, kExposure, obs_module_text("Grade.Exposure"), -4.0, 4.0, 0.05);
    obs_properties_add_float_slider(props, kContrast, obs_module_text("Grade.Contrast"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kTemp, obs_module_text("Grade.Temperature"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kTint, obs_module_text("Grade.Tint"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kVibrance, obs_module_text("Grade.Vibrance"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kSaturation, obs_module_text("Grade.Saturation"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kVignette, obs_module_text("Grade.Vignette"), -100.0, 100.0, 1.0);

    obs_property_t *showAdv = obs_properties_add_bool(props, kShowAdvanced,
                                                      obs_module_text("Common.ShowAdvanced"));
    obs_property_set_modified_callback(showAdv, on_vis_changed);

    obs_properties_t *adv = obs_properties_create();
    obs_properties_add_float_slider(adv, kHighlights, obs_module_text("Grade.Highlights"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kShadows, obs_module_text("Grade.Shadows"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kRolloff, obs_module_text("Grade.Rolloff"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kSharpen, obs_module_text("Grade.Sharpen"), 0.0, 100.0, 1.0);
    obs_properties_add_bool(adv, kSkinProtect, obs_module_text("Grade.SkinProtect"));
    obs_properties_add_float_slider(adv, kLiftR, obs_module_text("Grade.LiftR"), -0.5, 0.5, 0.01);
    obs_properties_add_float_slider(adv, kLiftG, obs_module_text("Grade.LiftG"), -0.5, 0.5, 0.01);
    obs_properties_add_float_slider(adv, kLiftB, obs_module_text("Grade.LiftB"), -0.5, 0.5, 0.01);
    obs_properties_add_float_slider(adv, kGammaR, obs_module_text("Grade.GammaR"), 0.5, 2.0, 0.01);
    obs_properties_add_float_slider(adv, kGammaG, obs_module_text("Grade.GammaG"), 0.5, 2.0, 0.01);
    obs_properties_add_float_slider(adv, kGammaB, obs_module_text("Grade.GammaB"), 0.5, 2.0, 0.01);
    obs_properties_add_float_slider(adv, kGainR, obs_module_text("Grade.GainR"), 0.2, 2.5, 0.01);
    obs_properties_add_float_slider(adv, kGainG, obs_module_text("Grade.GainG"), 0.2, 2.5, 0.01);
    obs_properties_add_float_slider(adv, kGainB, obs_module_text("Grade.GainB"), 0.2, 2.5, 0.01);
    obs_properties_add_color(adv, kSplitShadow, obs_module_text("Grade.SplitShadow"));
    obs_properties_add_color(adv, kSplitHighlight, obs_module_text("Grade.SplitHighlight"));
    obs_properties_add_float_slider(adv, kSplitStrength, obs_module_text("Grade.SplitStrength"), 0.0, 100.0, 1.0);
    obs_properties_add_path(adv, kLutPath, obs_module_text("Grade.LutFile"), OBS_PATH_FILE,
                            "Cube 3D/1D LUT (*.cube);;All Files (*.*)", nullptr);
    obs_properties_add_float_slider(adv, kLutStrength, obs_module_text("Grade.LutStrength"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kMix, obs_module_text("Common.Mix"), 0.0, 100.0, 1.0);
    obs_properties_add_group(props, "advanced_group", obs_module_text("Common.AdvancedGroup"),
                             OBS_GROUP_NORMAL, adv);
    return props;
}

void cg_tick(void *data, float)
{
    auto *f = static_cast<ColorGradeFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    f->width.store(target ? obs_source_get_base_width(target) : 0, std::memory_order_relaxed);
    f->height.store(target ? obs_source_get_base_height(target) : 0, std::memory_order_relaxed);
}

enum gs_color_space cg_get_color_space(void *data, size_t count,
                                       const enum gs_color_space *preferred)
{
    auto *f = static_cast<ColorGradeFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void cg_render(void *data, gs_effect_t *)
{
    auto *f = static_cast<ColorGradeFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t w = target ? obs_source_get_base_width(target) : 0;
    const uint32_t h = target ? obs_source_get_base_height(target) : 0;
    f->width.store(w, std::memory_order_relaxed);
    f->height.store(h, std::memory_order_relaxed);

    if (w == 0 || h == 0 || !f->effect) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    sync_lut_on_gfx(f);

    GradeSnapshot c;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        c = f->pending;
    }
    const bool lutReady = (f->lutTex != nullptr && f->lutSize >= 2);
    c.in.lut_active = lutReady;

    FxColorGradeUniforms u{};
    if (!fx_build_color_grade_uniforms(&c.in, &u) || u.is_neutral) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    const enum gs_color_format fmt = pick_target_format(cg_get_color_space(f, 0, nullptr));
    if (!capture_filter_input(f->source, f->input, w, h, fmt))
        return;
    gs_texture_t *srcTex = gs_texrender_get_texture(f->input);
    if (!srcTex)
        return;

    vec2 fs = {static_cast<float>(w), static_cast<float>(h)};
    vec4 wb0 = {u.wb_row0[0], u.wb_row0[1], u.wb_row0[2], 0.0f};
    vec4 wb1 = {u.wb_row1[0], u.wb_row1[1], u.wb_row1[2], 0.0f};
    vec4 wb2 = {u.wb_row2[0], u.wb_row2[1], u.wb_row2[2], 0.0f};
    vec4 lift = {u.lift[0], u.lift[1], u.lift[2], 0.0f};
    vec4 invG = {u.inv_gamma[0], u.inv_gamma[1], u.inv_gamma[2], 1.0f};
    vec4 gain = {u.gain[0], u.gain[1], u.gain[2], 1.0f};
    vec4 sSh = {u.split_shadow[0], u.split_shadow[1], u.split_shadow[2], 0.0f};
    vec4 sHi = {u.split_highlight[0], u.split_highlight[1], u.split_highlight[2], 0.0f};

    gs_effect_set_texture(f->pInput, srcTex);
    gs_effect_set_texture(f->pLutTex, lutReady ? f->lutTex : srcTex);
    gs_effect_set_vec2(f->pFrameSize, &fs);
    gs_effect_set_float(f->pExposure, u.exposure_gain);
    gs_effect_set_float(f->pContrast, u.contrast_amount);
    gs_effect_set_float(f->pHighlights, u.highlights_amount);
    gs_effect_set_float(f->pShadows, u.shadows_amount);
    gs_effect_set_vec4(f->pWb0, &wb0);
    gs_effect_set_vec4(f->pWb1, &wb1);
    gs_effect_set_vec4(f->pWb2, &wb2);
    gs_effect_set_float(f->pVibrance, u.vibrance_amount);
    gs_effect_set_float(f->pSaturation, u.saturation_gain);
    gs_effect_set_float(f->pVignette, u.vignette_amount);
    gs_effect_set_float(f->pSharpen, u.sharpen_amount);
    gs_effect_set_float(f->pRolloff, u.rolloff_amount);
    gs_effect_set_vec4(f->pLift, &lift);
    gs_effect_set_vec4(f->pInvGamma, &invG);
    gs_effect_set_vec4(f->pGain, &gain);
    gs_effect_set_vec4(f->pSplitShadow, &sSh);
    gs_effect_set_vec4(f->pSplitHighlight, &sHi);
    gs_effect_set_float(f->pSplitStrength, u.split_strength);
    gs_effect_set_float(f->pSkinProtect, u.skin_protect);
    gs_effect_set_float(f->pMix, u.mix_amount);
    gs_effect_set_int(f->pLutEnabled, lutReady ? 1 : 0);
    gs_effect_set_float(f->pLutSize, static_cast<float>(f->lutSize));
    gs_effect_set_float(f->pLutStrength, u.lut_strength);
    gs_effect_set_vec4(f->pLutMin, &f->lutDomainMin);
    gs_effect_set_vec4(f->pLutMax, &f->lutDomainMax);

    while (gs_effect_loop(f->effect, "Draw"))
        gs_draw_sprite(srcTex, 0, w, h);
}

} // namespace

void register_plexus_fx_color_grade_filter()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("Grade.Name"); };
    info.create = cg_create;
    info.destroy = cg_destroy;
    info.update = cg_update;
    info.get_defaults = cg_defaults;
    info.get_properties = cg_properties;
    info.video_tick = cg_tick;
    info.video_render = cg_render;
    info.video_get_color_space = cg_get_color_space;
    obs_register_source(&info);
}
