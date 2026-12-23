#include "RetroFxFilter.hpp"
#include "FxCommon.hpp"
#include "fx_ffi.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

namespace {

using namespace plexus::fx;

constexpr const char *kSourceId = "plexus_fx_retro_filter";
constexpr const char *kPreset = "quick_preset";
constexpr const char *kCrtCurve = "crt_curvature";
constexpr const char *kScanlines = "scanlines";
constexpr const char *kPhosphorMask = "phosphor_mask";
constexpr const char *kPhosphorStrength = "phosphor_strength";
constexpr const char *kVhsWear = "vhs_wear";
constexpr const char *kGlitch = "glitch_amount";
constexpr const char *kChromatic = "chromatic_px";
constexpr const char *kMix = "mix";
constexpr const char *kShowAdvanced = "show_advanced";

constexpr const char *kCrtBezel = "crt_bezel";
constexpr const char *kHalation = "halation";
constexpr const char *kVhsHeadTear = "vhs_head_tear";
constexpr const char *kVhsChromaBleed = "vhs_chroma_bleed";
constexpr const char *kInterlace = "interlace";
constexpr const char *kBayerDither = "bayer_dither";
constexpr const char *kPosterize = "posterize_levels";
constexpr const char *kPaletteMode = "palette_mode";
constexpr const char *kPaletteDark = "palette_dark";
constexpr const char *kPaletteLight = "palette_light";
constexpr const char *kFpsLimit = "fps_limit";

struct RetroSnapshot {
    FxRetroInput in{};
};

struct RetroFxFilter {
    obs_source_t *source = nullptr;
    std::mutex configMutex;
    RetroSnapshot pending{};

    std::atomic<uint32_t> width{0};
    std::atomic<uint32_t> height{0};
    std::atomic<float> elapsedSec{0.0f};
    std::atomic<float> holdAccumSec{0.0f};
    std::atomic<bool> holdRefreshDue{true};
    std::atomic<int> lastFpsLimit{0};

    // Graphics-thread-only resources
    gs_effect_t *effect = nullptr;
    gs_texrender_t *input = nullptr;
    gs_texrender_t *heldInput = nullptr;
    uint32_t heldW = 0;
    uint32_t heldH = 0;
    enum gs_color_format heldFmt = GS_RGBA;
    bool hasHeldFrame = false;
    float heldTime = 0.0f;

    gs_eparam_t *pInput = nullptr;
    gs_eparam_t *pFrameSize = nullptr;
    gs_eparam_t *pElapsed = nullptr;
    gs_eparam_t *pCrtCurve = nullptr;
    gs_eparam_t *pCrtBezel = nullptr;
    gs_eparam_t *pScanlines = nullptr;
    gs_eparam_t *pPhosphorMask = nullptr;
    gs_eparam_t *pPhosphorStrength = nullptr;
    gs_eparam_t *pHalation = nullptr;
    gs_eparam_t *pVhsWear = nullptr;
    gs_eparam_t *pVhsHeadTear = nullptr;
    gs_eparam_t *pVhsChromaBleed = nullptr;
    gs_eparam_t *pInterlace = nullptr;
    gs_eparam_t *pGlitch = nullptr;
    gs_eparam_t *pChromatic = nullptr;
    gs_eparam_t *pBayerDither = nullptr;
    gs_eparam_t *pPosterize = nullptr;
    gs_eparam_t *pPaletteMode = nullptr;
    gs_eparam_t *pPaletteDark = nullptr;
    gs_eparam_t *pPaletteLight = nullptr;
    gs_eparam_t *pMix = nullptr;
};

RetroSnapshot read_snapshot(obs_data_t *s)
{
    RetroSnapshot snap{};
    snap.in.crt_curvature = static_cast<float>(obs_data_get_double(s, kCrtCurve));
    snap.in.crt_bezel = static_cast<float>(obs_data_get_double(s, kCrtBezel));
    snap.in.scanlines = static_cast<float>(obs_data_get_double(s, kScanlines));
    snap.in.phosphor_mask = static_cast<int32_t>(std::clamp<long long>(obs_data_get_int(s, kPhosphorMask), 0, 3));
    snap.in.phosphor_strength = static_cast<float>(obs_data_get_double(s, kPhosphorStrength));
    snap.in.halation = static_cast<float>(obs_data_get_double(s, kHalation));
    snap.in.vhs_wear = static_cast<float>(obs_data_get_double(s, kVhsWear));
    snap.in.vhs_head_tear = static_cast<float>(obs_data_get_double(s, kVhsHeadTear));
    snap.in.vhs_chroma_bleed = static_cast<float>(obs_data_get_double(s, kVhsChromaBleed));
    snap.in.interlace = static_cast<float>(obs_data_get_double(s, kInterlace));
    snap.in.glitch_amount = static_cast<float>(obs_data_get_double(s, kGlitch));
    snap.in.chromatic_px = static_cast<float>(obs_data_get_double(s, kChromatic));
    snap.in.bayer_dither = static_cast<float>(obs_data_get_double(s, kBayerDither));
    snap.in.posterize_levels = static_cast<int32_t>(std::clamp<long long>(obs_data_get_int(s, kPosterize), 0, 64));
    snap.in.palette_mode = static_cast<int32_t>(std::clamp<long long>(obs_data_get_int(s, kPaletteMode), 0, 4));
    obs_abgr_to_rgb_floats(static_cast<uint32_t>(obs_data_get_int(s, kPaletteDark)),
                           snap.in.palette_dark_rgb);
    obs_abgr_to_rgb_floats(static_cast<uint32_t>(obs_data_get_int(s, kPaletteLight)),
                           snap.in.palette_light_rgb);
    snap.in.fps_limit = static_cast<int32_t>(std::clamp<long long>(obs_data_get_int(s, kFpsLimit), 0, 60));
    snap.in.mix = static_cast<float>(obs_data_get_double(s, kMix));
    return snap;
}

void retro_update(void *data, obs_data_t *s)
{
    auto *f = static_cast<RetroFxFilter *>(data);
    RetroSnapshot snap = read_snapshot(s);
    const int newFps = snap.in.fps_limit;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        f->pending = snap;
    }
    if (f->lastFpsLimit.exchange(newFps, std::memory_order_relaxed) != newFps) {
        f->holdAccumSec.store(0.0f, std::memory_order_relaxed);
        f->holdRefreshDue.store(true, std::memory_order_relaxed);
    }
}

void *retro_create(obs_data_t *s, obs_source_t *source)
{
    auto *f = new RetroFxFilter();
    f->source = source;
    obs_enter_graphics();
    f->effect = load_effect_checked("shaders/retro_fx.effect");
    if (f->effect) {
        auto *e = f->effect;
        f->pInput = gs_effect_get_param_by_name(e, "fx_input");
        f->pFrameSize = gs_effect_get_param_by_name(e, "frame_size");
        f->pElapsed = gs_effect_get_param_by_name(e, "elapsed_time");
        f->pCrtCurve = gs_effect_get_param_by_name(e, "crt_curvature");
        f->pCrtBezel = gs_effect_get_param_by_name(e, "crt_bezel");
        f->pScanlines = gs_effect_get_param_by_name(e, "scanlines");
        f->pPhosphorMask = gs_effect_get_param_by_name(e, "phosphor_mask");
        f->pPhosphorStrength = gs_effect_get_param_by_name(e, "phosphor_strength");
        f->pHalation = gs_effect_get_param_by_name(e, "halation");
        f->pVhsWear = gs_effect_get_param_by_name(e, "vhs_wear");
        f->pVhsHeadTear = gs_effect_get_param_by_name(e, "vhs_head_tear");
        f->pVhsChromaBleed = gs_effect_get_param_by_name(e, "vhs_chroma_bleed");
        f->pInterlace = gs_effect_get_param_by_name(e, "interlace");
        f->pGlitch = gs_effect_get_param_by_name(e, "glitch_amount");
        f->pChromatic = gs_effect_get_param_by_name(e, "chromatic_px");
        f->pBayerDither = gs_effect_get_param_by_name(e, "bayer_dither");
        f->pPosterize = gs_effect_get_param_by_name(e, "posterize_steps");
        f->pPaletteMode = gs_effect_get_param_by_name(e, "palette_mode");
        f->pPaletteDark = gs_effect_get_param_by_name(e, "palette_dark");
        f->pPaletteLight = gs_effect_get_param_by_name(e, "palette_light");
        f->pMix = gs_effect_get_param_by_name(e, "mix_amount");
    }
    obs_leave_graphics();
    retro_update(f, s);
    return f;
}

void retro_destroy(void *data)
{
    auto *f = static_cast<RetroFxFilter *>(data);
    obs_enter_graphics();
    gs_effect_destroy(f->effect);
    destroy_target(f->input);
    destroy_target(f->heldInput);
    obs_leave_graphics();
    delete f;
}

void retro_defaults(obs_data_t *s)
{
    obs_data_set_default_int(s, kPreset, 0);
    obs_data_set_default_double(s, kCrtCurve, 0.0);
    obs_data_set_default_double(s, kCrtBezel, 0.0);
    obs_data_set_default_double(s, kScanlines, 0.0);
    obs_data_set_default_int(s, kPhosphorMask, 0);
    obs_data_set_default_double(s, kPhosphorStrength, 45.0);
    obs_data_set_default_double(s, kHalation, 0.0);
    obs_data_set_default_double(s, kVhsWear, 0.0);
    obs_data_set_default_double(s, kVhsHeadTear, 0.0);
    obs_data_set_default_double(s, kVhsChromaBleed, 0.0);
    obs_data_set_default_double(s, kInterlace, 0.0);
    obs_data_set_default_double(s, kGlitch, 0.0);
    obs_data_set_default_double(s, kChromatic, 0.0);
    obs_data_set_default_double(s, kBayerDither, 0.0);
    obs_data_set_default_int(s, kPosterize, 0);
    obs_data_set_default_int(s, kPaletteMode, 0);
    obs_data_set_default_int(s, kPaletteDark, argb_to_obs_abgr(0xFF07111C));
    obs_data_set_default_int(s, kPaletteLight, argb_to_obs_abgr(0xFF3CA0FF));
    obs_data_set_default_int(s, kFpsLimit, 0);
    obs_data_set_default_double(s, kMix, 100.0);
    obs_data_set_default_bool(s, kShowAdvanced, false);
}

void update_visibility(obs_properties_t *props, obs_data_t *s)
{
    const bool showAdv = obs_data_get_bool(s, kShowAdvanced);
    const bool maskOn = obs_data_get_int(s, kPhosphorMask) > 0;
    const bool customPal = obs_data_get_int(s, kPaletteMode) == 1;

    if (obs_property_t *p = obs_properties_get(props, kPhosphorStrength))
        obs_property_set_visible(p, maskOn);
    if (obs_property_t *p = obs_properties_get(props, "advanced_group"))
        obs_property_set_visible(p, showAdv);
    if (obs_property_t *gp = obs_properties_get(props, "advanced_group")) {
        if (obs_properties_t *adv = obs_property_group_content(gp)) {
            if (obs_property_t *p = obs_properties_get(adv, kPaletteDark))
                obs_property_set_visible(p, customPal);
            if (obs_property_t *p = obs_properties_get(adv, kPaletteLight))
                obs_property_set_visible(p, customPal);
        }
    }
}

bool on_preset_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    const uint32_t id = static_cast<uint32_t>(obs_data_get_int(s, kPreset));
    if (id == 0)
        return false;
    FxRetroPreset p{};
    if (!fx_retro_get_preset(id, &p))
        return false;

    obs_data_set_double(s, kCrtCurve, p.crt_curvature);
    obs_data_set_double(s, kCrtBezel, p.crt_bezel);
    obs_data_set_double(s, kScanlines, p.scanlines);
    obs_data_set_int(s, kPhosphorMask, p.phosphor_mask);
    obs_data_set_double(s, kPhosphorStrength, p.phosphor_strength);
    obs_data_set_double(s, kHalation, p.halation);
    obs_data_set_double(s, kVhsWear, p.vhs_wear);
    obs_data_set_double(s, kVhsHeadTear, p.vhs_head_tear);
    obs_data_set_double(s, kVhsChromaBleed, p.vhs_chroma_bleed);
    obs_data_set_double(s, kInterlace, p.interlace);
    obs_data_set_double(s, kGlitch, p.glitch_amount);
    obs_data_set_double(s, kChromatic, p.chromatic_px);
    obs_data_set_double(s, kBayerDither, p.bayer_dither);
    obs_data_set_int(s, kPosterize, p.posterize_levels);
    obs_data_set_int(s, kPaletteMode, p.palette_mode);
    obs_data_set_int(s, kPaletteDark, argb_to_obs_abgr(p.palette_dark_argb));
    obs_data_set_int(s, kPaletteLight, argb_to_obs_abgr(p.palette_light_argb));
    obs_data_set_int(s, kFpsLimit, p.fps_limit);
    obs_data_set_double(s, kMix, 100.0);
    update_visibility(props, s);
    return true;
}

bool on_vis_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    update_visibility(props, s);
    return true;
}

obs_properties_t *retro_properties(void *)
{
    obs_properties_t *props = obs_properties_create();
    obs_property_t *preset = obs_properties_add_list(props, kPreset, obs_module_text("Common.Preset"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Common.Preset.Custom"), 0);
    obs_property_list_add_int(preset, obs_module_text("Retro.Preset.TrinitronCRT"), 1);
    obs_property_list_add_int(preset, obs_module_text("Retro.Preset.WornVHS"), 2);
    obs_property_list_add_int(preset, obs_module_text("Retro.Preset.CyberGlitch"), 3);
    obs_property_list_add_int(preset, obs_module_text("Retro.Preset.ObraDinn"), 4);
    obs_property_list_add_int(preset, obs_module_text("Retro.Preset.CyanTerminal"), 5);
    obs_property_list_add_int(preset, obs_module_text("Retro.Preset.GameBoyDMG"), 6);
    obs_property_list_add_int(preset, obs_module_text("Retro.Preset.AnalogLens"), 7);
    obs_property_list_add_int(preset, obs_module_text("Retro.Preset.StopMotion12"), 8);
    obs_property_set_modified_callback(preset, on_preset_changed);

    obs_properties_add_float_slider(props, kCrtCurve, obs_module_text("Retro.CrtCurvature"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kScanlines, obs_module_text("Retro.Scanlines"), 0.0, 100.0, 1.0);
    obs_property_t *pm = obs_properties_add_list(props, kPhosphorMask, obs_module_text("Retro.PhosphorMask"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(pm, obs_module_text("Retro.Phosphor.Off"), 0);
    obs_property_list_add_int(pm, obs_module_text("Retro.Phosphor.ApertureGrille"), 1);
    obs_property_list_add_int(pm, obs_module_text("Retro.Phosphor.ShadowMask"), 2);
    obs_property_list_add_int(pm, obs_module_text("Retro.Phosphor.SlotMask"), 3);
    obs_property_set_modified_callback(pm, on_vis_changed);
    obs_properties_add_float_slider(props, kPhosphorStrength, obs_module_text("Retro.PhosphorStrength"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kVhsWear, obs_module_text("Retro.VhsWear"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kGlitch, obs_module_text("Retro.GlitchAmount"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kChromatic, obs_module_text("Retro.ChromaticPx"), 0.0, 24.0, 0.2);
    obs_properties_add_float_slider(props, kMix, obs_module_text("Common.Mix"), 0.0, 100.0, 1.0);

    obs_property_t *showAdv = obs_properties_add_bool(props, kShowAdvanced,
                                                      obs_module_text("Common.ShowAdvanced"));
    obs_property_set_modified_callback(showAdv, on_vis_changed);

    obs_properties_t *adv = obs_properties_create();
    obs_properties_add_float_slider(adv, kCrtBezel, obs_module_text("Retro.CrtBezel"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kHalation, obs_module_text("Retro.Halation"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kVhsHeadTear, obs_module_text("Retro.VhsHeadTear"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kVhsChromaBleed, obs_module_text("Retro.VhsChromaBleed"), 0.0, 12.0, 0.2);
    obs_properties_add_float_slider(adv, kInterlace, obs_module_text("Retro.Interlace"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kBayerDither, obs_module_text("Retro.BayerDither"), 0.0, 100.0, 1.0);
    obs_properties_add_int_slider(adv, kPosterize, obs_module_text("Retro.PosterizeLevels"), 0, 64, 1);

    obs_property_t *pal = obs_properties_add_list(adv, kPaletteMode, obs_module_text("Retro.PaletteMode"),
                                                  OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(pal, obs_module_text("Retro.Palette.Full"), 0);
    obs_property_list_add_int(pal, obs_module_text("Retro.Palette.CustomDuotone"), 1);
    obs_property_list_add_int(pal, obs_module_text("Retro.Palette.CyberTerminal"), 2);
    obs_property_list_add_int(pal, obs_module_text("Retro.Palette.GameBoyDMG"), 3);
    obs_property_list_add_int(pal, obs_module_text("Retro.Palette.AmberCRT"), 4);
    obs_property_set_modified_callback(pal, on_vis_changed);
    obs_properties_add_color(adv, kPaletteDark, obs_module_text("Retro.PaletteDark"));
    obs_properties_add_color(adv, kPaletteLight, obs_module_text("Retro.PaletteLight"));
    obs_properties_add_int_slider(adv, kFpsLimit, obs_module_text("Retro.FpsLimit"), 0, 60, 1);

    obs_properties_add_group(props, "advanced_group", obs_module_text("Common.AdvancedGroup"),
                             OBS_GROUP_NORMAL, adv);
    return props;
}

void retro_tick(void *data, float seconds)
{
    auto *f = static_cast<RetroFxFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    f->width.store(target ? obs_source_get_base_width(target) : 0, std::memory_order_relaxed);
    f->height.store(target ? obs_source_get_base_height(target) : 0, std::memory_order_relaxed);

    if (seconds > 0.0f) {
        const float dt = std::min(seconds, 0.25f);
        float t = f->elapsedSec.load(std::memory_order_relaxed) + dt;
        if (t > 36000.0f)
            t = std::fmod(t, 36000.0f);
        f->elapsedSec.store(t, std::memory_order_relaxed);

        const int fps = f->lastFpsLimit.load(std::memory_order_relaxed);
        if (fps > 0) {
            const float period = 1.0f / static_cast<float>(fps);
            float acc = f->holdAccumSec.load(std::memory_order_relaxed) + dt;
            if (acc >= period) {
                acc = std::fmod(acc, period);
                f->holdRefreshDue.store(true, std::memory_order_relaxed);
            }
            f->holdAccumSec.store(acc, std::memory_order_relaxed);
        }
    }
}

enum gs_color_space retro_get_color_space(void *data, size_t count,
                                          const enum gs_color_space *preferred)
{
    auto *f = static_cast<RetroFxFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void retro_render(void *data, gs_effect_t *)
{
    auto *f = static_cast<RetroFxFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t w = target ? obs_source_get_base_width(target) : 0;
    const uint32_t h = target ? obs_source_get_base_height(target) : 0;
    f->width.store(w, std::memory_order_relaxed);
    f->height.store(h, std::memory_order_relaxed);

    if (w == 0 || h == 0 || !f->effect) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    RetroSnapshot snap;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        snap = f->pending;
    }

    FxRetroUniforms u{};
    if (!fx_build_retro_uniforms(&snap.in, &u) || u.is_neutral) {
        f->hasHeldFrame = false;
        destroy_target(f->heldInput);
        obs_source_skip_video_filter(f->source);
        return;
    }

    const enum gs_color_format fmt = pick_target_format(retro_get_color_space(f, 0, nullptr));
    gs_texture_t *srcTex = nullptr;
    float timeVal = f->elapsedSec.load(std::memory_order_relaxed);

    if (snap.in.fps_limit > 0) {
        const bool dimChanged = (!f->hasHeldFrame || f->heldW != w || f->heldH != h || f->heldFmt != fmt);
        const bool refresh = dimChanged || f->holdRefreshDue.exchange(false, std::memory_order_relaxed);
        if (refresh) {
            if (!capture_filter_input(f->source, f->heldInput, w, h, fmt))
                return;
            f->heldW = w;
            f->heldH = h;
            f->heldFmt = fmt;
            f->hasHeldFrame = true;
            f->heldTime = timeVal;
        }
        srcTex = f->heldInput ? gs_texrender_get_texture(f->heldInput) : nullptr;
        timeVal = f->heldTime;
    } else {
        f->hasHeldFrame = false;
        destroy_target(f->heldInput);
        if (!capture_filter_input(f->source, f->input, w, h, fmt))
            return;
        srcTex = f->input ? gs_texrender_get_texture(f->input) : nullptr;
    }

    if (!srcTex)
        return;

    vec2 fs = {static_cast<float>(w), static_cast<float>(h)};
    vec4 pDark = {u.palette_dark[0], u.palette_dark[1], u.palette_dark[2], u.palette_dark[3]};
    vec4 pLight = {u.palette_light[0], u.palette_light[1], u.palette_light[2], u.palette_light[3]};

    gs_effect_set_texture(f->pInput, srcTex);
    gs_effect_set_vec2(f->pFrameSize, &fs);
    gs_effect_set_float(f->pElapsed, timeVal);
    gs_effect_set_float(f->pCrtCurve, u.crt_curvature);
    gs_effect_set_float(f->pCrtBezel, u.crt_bezel);
    gs_effect_set_float(f->pScanlines, u.scanlines);
    gs_effect_set_int(f->pPhosphorMask, u.phosphor_mask);
    gs_effect_set_float(f->pPhosphorStrength, u.phosphor_strength);
    gs_effect_set_float(f->pHalation, u.halation);
    gs_effect_set_float(f->pVhsWear, u.vhs_wear);
    gs_effect_set_float(f->pVhsHeadTear, u.vhs_head_tear);
    gs_effect_set_float(f->pVhsChromaBleed, u.vhs_chroma_bleed);
    gs_effect_set_float(f->pInterlace, u.interlace);
    gs_effect_set_float(f->pGlitch, u.glitch_amount);
    gs_effect_set_float(f->pChromatic, u.chromatic_px);
    gs_effect_set_float(f->pBayerDither, u.bayer_dither);
    gs_effect_set_float(f->pPosterize, u.posterize_steps);
    gs_effect_set_int(f->pPaletteMode, u.palette_mode);
    gs_effect_set_vec4(f->pPaletteDark, &pDark);
    gs_effect_set_vec4(f->pPaletteLight, &pLight);
    gs_effect_set_float(f->pMix, u.mix_amount);

    while (gs_effect_loop(f->effect, "Draw"))
        gs_draw_sprite(srcTex, 0, w, h);
}

} // namespace

void register_plexus_fx_retro_filter()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("Retro.Name"); };
    info.create = retro_create;
    info.destroy = retro_destroy;
    info.update = retro_update;
    info.get_defaults = retro_defaults;
    info.get_properties = retro_properties;
    info.video_tick = retro_tick;
    info.video_render = retro_render;
    info.video_get_color_space = retro_get_color_space;
    obs_register_source(&info);
}
