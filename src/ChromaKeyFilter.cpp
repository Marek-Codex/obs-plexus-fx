#include "ChromaKeyFilter.hpp"
#include "FxCommon.hpp"
#include "fx_ffi.h"

#include <algorithm>
#include <atomic>
#include <mutex>

namespace {

using namespace plexus::fx;

constexpr const char *kSourceId = "plexus_fx_chroma_key_filter";
constexpr const char *kPreset = "quick_preset";
constexpr const char *kScreenType = "screen_type";
constexpr const char *kKeyColor = "key_color";
constexpr const char *kSimilarity = "similarity";
constexpr const char *kSmoothness = "smoothness";
constexpr const char *kSpill = "spill";
constexpr const char *kChokePx = "choke_px";
constexpr const char *kShowAdvanced = "show_advanced";

constexpr const char *kViewMode = "view_mode";
constexpr const char *kClipBlack = "clip_black";
constexpr const char *kClipWhite = "clip_white";
constexpr const char *kShadowAssist = "shadow_assist";
constexpr const char *kHairDetail = "hair_detail";
constexpr const char *kFeatherPx = "feather_px";
constexpr const char *kLumaRestore = "spill_luma_restore";
constexpr const char *kSpillTint = "spill_tint";
constexpr const char *kSpillTintStrength = "spill_tint_strength";

constexpr uint32_t kDefaultGreenArgb = 0xFF18C824;
constexpr uint32_t kDefaultBlueArgb = 0xFF1448D8;
constexpr uint32_t kDefaultMagentaArgb = 0xFFD818C8;

struct ChromaSnapshot {
    FxChromaKeyInput in{};
    uint32_t keyColorAbgr = 0;
    uint32_t spillTintAbgr = 0;
};

struct ChromaKeyFilter {
    obs_source_t *source = nullptr;
    std::mutex configMutex;
    ChromaSnapshot pending{};

    std::atomic<uint32_t> outW{0};
    std::atomic<uint32_t> outH{0};

    gs_effect_t *effect = nullptr;
    gs_texrender_t *input = nullptr;
    gs_texrender_t *matteRender = nullptr;

    gs_eparam_t *pInput = nullptr;
    gs_eparam_t *pMatteTex = nullptr;
    gs_eparam_t *pTexelSize = nullptr;
    gs_eparam_t *pKeyLin = nullptr;
    gs_eparam_t *pUKey = nullptr;
    gs_eparam_t *pUOrth = nullptr;
    gs_eparam_t *pSimLow = nullptr;
    gs_eparam_t *pSimHigh = nullptr;
    gs_eparam_t *pClipBlack = nullptr;
    gs_eparam_t *pClipWhite = nullptr;
    gs_eparam_t *pShadowAssist = nullptr;
    gs_eparam_t *pHairDetail = nullptr;
    gs_eparam_t *pChokePx = nullptr;
    gs_eparam_t *pFeatherPx = nullptr;
    gs_eparam_t *pSpill = nullptr;
    gs_eparam_t *pLumaRestore = nullptr;
    gs_eparam_t *pSpillTint = nullptr;
    gs_eparam_t *pViewMode = nullptr;
};

ChromaSnapshot read_snapshot(obs_data_t *s)
{
    ChromaSnapshot c;
    c.keyColorAbgr = static_cast<uint32_t>(obs_data_get_int(s, kKeyColor));
    c.spillTintAbgr = static_cast<uint32_t>(obs_data_get_int(s, kSpillTint));
    obs_abgr_to_rgb_floats(c.keyColorAbgr, c.in.key_color_srgb);
    obs_abgr_to_rgb_floats(c.spillTintAbgr, c.in.spill_tint_rgb);

    c.in.similarity = std::clamp(static_cast<float>(obs_data_get_double(s, kSimilarity)), 0.01f, 1.0f);
    c.in.smoothness = std::clamp(static_cast<float>(obs_data_get_double(s, kSmoothness)), 0.005f, 0.5f);
    c.in.spill = std::clamp(static_cast<float>(obs_data_get_double(s, kSpill)), 0.0f, 100.0f);
    c.in.choke_px = std::clamp(static_cast<float>(obs_data_get_double(s, kChokePx)), -6.0f, 6.0f);
    c.in.feather_px = std::clamp(static_cast<float>(obs_data_get_double(s, kFeatherPx)), 0.0f, 8.0f);
    c.in.clip_black = std::clamp(static_cast<float>(obs_data_get_double(s, kClipBlack)), 0.0f, 95.0f);
    c.in.clip_white = std::clamp(static_cast<float>(obs_data_get_double(s, kClipWhite)), 5.0f, 100.0f);
    c.in.shadow_assist = std::clamp(static_cast<float>(obs_data_get_double(s, kShadowAssist)), 0.0f, 100.0f);
    c.in.hair_detail = std::clamp(static_cast<float>(obs_data_get_double(s, kHairDetail)), 0.0f, 100.0f);
    c.in.spill_luma_restore = std::clamp(static_cast<float>(obs_data_get_double(s, kLumaRestore)), 0.0f, 100.0f);
    c.in.spill_tint_strength = std::clamp(static_cast<float>(obs_data_get_double(s, kSpillTintStrength)), 0.0f, 100.0f);
    c.in.view_mode = static_cast<int32_t>(std::clamp<long long>(obs_data_get_int(s, kViewMode), 0, 3));
    return c;
}

void chroma_update(void *data, obs_data_t *s)
{
    auto *f = static_cast<ChromaKeyFilter *>(data);
    ChromaSnapshot snap = read_snapshot(s);
    std::lock_guard<std::mutex> lk(f->configMutex);
    f->pending = snap;
}

void *chroma_create(obs_data_t *s, obs_source_t *source)
{
    auto *f = new ChromaKeyFilter();
    f->source = source;
    obs_enter_graphics();
    f->effect = load_effect_checked("shaders/chroma_key.effect");
    if (f->effect) {
        auto *e = f->effect;
        f->pInput = gs_effect_get_param_by_name(e, "fx_input");
        f->pMatteTex = gs_effect_get_param_by_name(e, "matte_tex");
        f->pTexelSize = gs_effect_get_param_by_name(e, "texel_size");
        f->pKeyLin = gs_effect_get_param_by_name(e, "key_linear");
        f->pUKey = gs_effect_get_param_by_name(e, "u_key");
        f->pUOrth = gs_effect_get_param_by_name(e, "u_orth");
        f->pSimLow = gs_effect_get_param_by_name(e, "sim_low");
        f->pSimHigh = gs_effect_get_param_by_name(e, "sim_high");
        f->pClipBlack = gs_effect_get_param_by_name(e, "clip_black_01");
        f->pClipWhite = gs_effect_get_param_by_name(e, "clip_white_01");
        f->pShadowAssist = gs_effect_get_param_by_name(e, "shadow_assist_01");
        f->pHairDetail = gs_effect_get_param_by_name(e, "hair_detail_01");
        f->pChokePx = gs_effect_get_param_by_name(e, "choke_px");
        f->pFeatherPx = gs_effect_get_param_by_name(e, "feather_px");
        f->pSpill = gs_effect_get_param_by_name(e, "spill_01");
        f->pLumaRestore = gs_effect_get_param_by_name(e, "luma_restore_01");
        f->pSpillTint = gs_effect_get_param_by_name(e, "spill_tint_lin");
        f->pViewMode = gs_effect_get_param_by_name(e, "view_mode");
    }
    obs_leave_graphics();
    chroma_update(f, s);
    return f;
}

void chroma_destroy(void *data)
{
    auto *f = static_cast<ChromaKeyFilter *>(data);
    obs_enter_graphics();
    gs_effect_destroy(f->effect);
    destroy_target(f->input);
    destroy_target(f->matteRender);
    obs_leave_graphics();
    delete f;
}

void chroma_defaults(obs_data_t *s)
{
    obs_data_set_default_int(s, kPreset, 0);
    obs_data_set_default_int(s, kScreenType, 0);
    obs_data_set_default_int(s, kKeyColor, argb_to_obs_abgr(kDefaultGreenArgb));
    obs_data_set_default_double(s, kSimilarity, 0.42);
    obs_data_set_default_double(s, kSmoothness, 0.10);
    obs_data_set_default_double(s, kSpill, 80.0);
    obs_data_set_default_double(s, kChokePx, 0.6);
    obs_data_set_default_bool(s, kShowAdvanced, false);

    obs_data_set_default_int(s, kViewMode, 0);
    obs_data_set_default_double(s, kClipBlack, 6.0);
    obs_data_set_default_double(s, kClipWhite, 94.0);
    obs_data_set_default_double(s, kShadowAssist, 30.0);
    obs_data_set_default_double(s, kHairDetail, 35.0);
    obs_data_set_default_double(s, kFeatherPx, 0.8);
    obs_data_set_default_double(s, kLumaRestore, 75.0);
    obs_data_set_default_int(s, kSpillTint, argb_to_obs_abgr(0xFF808080));
    obs_data_set_default_double(s, kSpillTintStrength, 0.0);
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
    FxChromaKeyPreset p{};
    if (!fx_chroma_key_get_preset(id, &p))
        return false;
    obs_data_set_int(s, kScreenType, p.screen_type);
    obs_data_set_int(s, kKeyColor, argb_to_obs_abgr(p.key_color_argb));
    obs_data_set_double(s, kSimilarity, p.similarity);
    obs_data_set_double(s, kSmoothness, p.smoothness);
    obs_data_set_double(s, kSpill, p.spill);
    obs_data_set_double(s, kChokePx, p.choke_px);
    obs_data_set_double(s, kFeatherPx, p.feather_px);
    obs_data_set_double(s, kClipBlack, p.clip_black);
    obs_data_set_double(s, kClipWhite, p.clip_white);
    obs_data_set_double(s, kShadowAssist, p.shadow_assist);
    obs_data_set_double(s, kHairDetail, p.hair_detail);
    obs_data_set_double(s, kLumaRestore, p.spill_luma_restore);
    update_visibility(props, s);
    return true;
}

bool on_screen_type_changed(obs_properties_t *, obs_property_t *, obs_data_t *s)
{
    const int64_t st = obs_data_get_int(s, kScreenType);
    if (st == 0) {
        obs_data_set_int(s, kKeyColor, argb_to_obs_abgr(kDefaultGreenArgb));
        return true;
    }
    if (st == 1) {
        obs_data_set_int(s, kKeyColor, argb_to_obs_abgr(kDefaultBlueArgb));
        return true;
    }
    if (st == 2) {
        obs_data_set_int(s, kKeyColor, argb_to_obs_abgr(kDefaultMagentaArgb));
        return true;
    }
    return false;
}

bool on_vis_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    update_visibility(props, s);
    return true;
}

obs_properties_t *chroma_properties(void *)
{
    obs_properties_t *props = obs_properties_create();
    obs_property_t *preset = obs_properties_add_list(props, kPreset, obs_module_text("Common.Preset"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Common.Preset.Custom"), 0);
    obs_property_list_add_int(preset, obs_module_text("Chroma.Preset.StudioGreen"), 1);
    obs_property_list_add_int(preset, obs_module_text("Chroma.Preset.UnevenGreen"), 2);
    obs_property_list_add_int(preset, obs_module_text("Chroma.Preset.FineHair"), 3);
    obs_property_list_add_int(preset, obs_module_text("Chroma.Preset.StudioBlue"), 4);
    obs_property_list_add_int(preset, obs_module_text("Chroma.Preset.DigitalGreen"), 5);
    obs_property_list_add_int(preset, obs_module_text("Chroma.Preset.MagentaUI"), 6);
    obs_property_set_modified_callback(preset, on_preset_changed);

    obs_property_t *st = obs_properties_add_list(props, kScreenType, obs_module_text("Chroma.ScreenType"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(st, obs_module_text("Chroma.Screen.Green"), 0);
    obs_property_list_add_int(st, obs_module_text("Chroma.Screen.Blue"), 1);
    obs_property_list_add_int(st, obs_module_text("Chroma.Screen.Magenta"), 2);
    obs_property_list_add_int(st, obs_module_text("Chroma.Screen.Custom"), 3);
    obs_property_set_modified_callback(st, on_screen_type_changed);

    obs_properties_add_color(props, kKeyColor, obs_module_text("Chroma.KeyColor"));
    obs_properties_add_float_slider(props, kSimilarity, obs_module_text("Chroma.Similarity"), 0.01, 1.0, 0.005);
    obs_properties_add_float_slider(props, kSmoothness, obs_module_text("Chroma.Smoothness"), 0.005, 0.5, 0.005);
    obs_properties_add_float_slider(props, kSpill, obs_module_text("Chroma.Spill"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(props, kChokePx, obs_module_text("Chroma.Choke"), -6.0, 6.0, 0.1);

    obs_property_t *showAdv = obs_properties_add_bool(props, kShowAdvanced,
                                                      obs_module_text("Common.ShowAdvanced"));
    obs_property_set_modified_callback(showAdv, on_vis_changed);

    obs_properties_t *adv = obs_properties_create();
    obs_property_t *vm = obs_properties_add_list(adv, kViewMode, obs_module_text("Chroma.ViewMode"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(vm, obs_module_text("Chroma.View.Final"), 0);
    obs_property_list_add_int(vm, obs_module_text("Chroma.View.AlphaBW"), 1);
    obs_property_list_add_int(vm, obs_module_text("Chroma.View.Status"), 2);
    obs_property_list_add_int(vm, obs_module_text("Chroma.View.Despilled"), 3);

    obs_properties_add_float_slider(adv, kClipBlack, obs_module_text("Chroma.ClipBlack"), 0.0, 95.0, 1.0);
    obs_properties_add_float_slider(adv, kClipWhite, obs_module_text("Chroma.ClipWhite"), 5.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kShadowAssist, obs_module_text("Chroma.ShadowAssist"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kHairDetail, obs_module_text("Chroma.HairDetail"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kFeatherPx, obs_module_text("Chroma.Feather"), 0.0, 8.0, 0.1);
    obs_properties_add_float_slider(adv, kLumaRestore, obs_module_text("Chroma.LumaRestore"), 0.0, 100.0, 1.0);
    obs_properties_add_color(adv, kSpillTint, obs_module_text("Chroma.SpillTint"));
    obs_properties_add_float_slider(adv, kSpillTintStrength, obs_module_text("Chroma.SpillTintStrength"), 0.0, 100.0, 1.0);

    obs_properties_add_group(props, "advanced_group", obs_module_text("Common.AdvancedGroup"),
                             OBS_GROUP_NORMAL, adv);
    return props;
}

void chroma_tick(void *data, float)
{
    auto *f = static_cast<ChromaKeyFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    f->outW.store(target ? obs_source_get_base_width(target) : 0, std::memory_order_relaxed);
    f->outH.store(target ? obs_source_get_base_height(target) : 0, std::memory_order_relaxed);
}

uint32_t chroma_get_width(void *data)
{
    return static_cast<ChromaKeyFilter *>(data)->outW.load(std::memory_order_relaxed);
}

uint32_t chroma_get_height(void *data)
{
    return static_cast<ChromaKeyFilter *>(data)->outH.load(std::memory_order_relaxed);
}

enum gs_color_space chroma_get_color_space(void *data, size_t count,
                                           const enum gs_color_space *preferred)
{
    auto *f = static_cast<ChromaKeyFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void chroma_render(void *data, gs_effect_t *)
{
    auto *f = static_cast<ChromaKeyFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t w = target ? obs_source_get_base_width(target) : 0;
    const uint32_t h = target ? obs_source_get_base_height(target) : 0;
    f->outW.store(w, std::memory_order_relaxed);
    f->outH.store(h, std::memory_order_relaxed);

    if (w == 0 || h == 0 || !f->effect) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    ChromaSnapshot c;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        c = f->pending;
    }

    FxChromaKeyUniforms u{};
    if (!fx_build_chroma_key_uniforms(&c.in, &u)) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    const enum gs_color_format fmt = pick_target_format(chroma_get_color_space(f, 0, nullptr));
    if (!capture_filter_input(f->source, f->input, w, h, fmt))
        return;
    gs_texture_t *srcTex = gs_texrender_get_texture(f->input);
    if (!srcTex)
        return;

    vec2 texelSize = {1.0f / static_cast<float>(w), 1.0f / static_cast<float>(h)};
    vec4 keyLin = {u.key_linear[0], u.key_linear[1], u.key_linear[2], u.key_linear[3]};
    vec4 uKey = {u.u_key[0], u.u_key[1], u.u_key[2], u.u_key[3]};
    vec4 uOrth = {u.u_orth[0], u.u_orth[1], u.u_orth[2], u.u_orth[3]};
    vec4 spillTint = {u.spill_tint_lin[0], u.spill_tint_lin[1], u.spill_tint_lin[2],
                      u.spill_tint_lin[3]};

    // Note: terminating call of gs_effect_loop() clears all effect params in libobs,
    // so re-bind all uniforms before BOTH MattePass and CompositePass!
    auto bind_params = [&](gs_texture_t *matteTex) {
        gs_effect_set_texture(f->pInput, srcTex);
        gs_effect_set_texture(f->pMatteTex, matteTex);
        gs_effect_set_vec2(f->pTexelSize, &texelSize);
        gs_effect_set_vec4(f->pKeyLin, &keyLin);
        gs_effect_set_vec4(f->pUKey, &uKey);
        gs_effect_set_vec4(f->pUOrth, &uOrth);
        gs_effect_set_float(f->pSimLow, u.sim_low);
        gs_effect_set_float(f->pSimHigh, u.sim_high);
        gs_effect_set_float(f->pClipBlack, u.clip_black_01);
        gs_effect_set_float(f->pClipWhite, u.clip_white_01);
        gs_effect_set_float(f->pShadowAssist, u.shadow_assist_01);
        gs_effect_set_float(f->pHairDetail, u.hair_detail_01);
        gs_effect_set_float(f->pChokePx, u.choke_px);
        gs_effect_set_float(f->pFeatherPx, u.feather_px);
        gs_effect_set_float(f->pSpill, u.spill_01);
        gs_effect_set_float(f->pLumaRestore, u.luma_restore_01);
        gs_effect_set_vec4(f->pSpillTint, &spillTint);
        gs_effect_set_int(f->pViewMode, u.view_mode);
    };

    // 1) Matte generation pass (GS_RGBA16F stores alpha, orig_a, lum, 1)
    bind_params(srcTex);
    if (!render_effect_pass(f->matteRender, srcTex, f->effect, "MattePass", w, h, GS_RGBA16F))
        return;
    gs_texture_t *matteTex = gs_texrender_get_texture(f->matteRender);
    if (!matteTex)
        return;

    // 2) Final composite / diagnostic pass directly to OBS output
    bind_params(matteTex);
    while (gs_effect_loop(f->effect, "CompositePass"))
        gs_draw_sprite(srcTex, 0, w, h);
}

} // namespace

void register_plexus_fx_chroma_key_filter()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("Chroma.Name"); };
    info.create = chroma_create;
    info.destroy = chroma_destroy;
    info.update = chroma_update;
    info.get_defaults = chroma_defaults;
    info.get_properties = chroma_properties;
    info.video_tick = chroma_tick;
    info.video_render = chroma_render;
    info.get_width = chroma_get_width;
    info.get_height = chroma_get_height;
    info.video_get_color_space = chroma_get_color_space;
    obs_register_source(&info);
}
