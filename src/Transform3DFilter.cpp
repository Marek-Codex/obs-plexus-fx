#include "Transform3DFilter.hpp"
#include "FxCommon.hpp"
#include "fx_ffi.h"

#include <algorithm>
#include <atomic>
#include <mutex>

namespace {

using namespace plexus::fx;

constexpr const char *kSourceId = "plexus_fx_transform3d_filter";
constexpr const char *kPreset = "quick_preset";
constexpr const char *kMode = "mode";
constexpr const char *kPitch = "pitch";
constexpr const char *kYaw = "yaw";
constexpr const char *kRoll = "roll";
constexpr const char *kScaleX = "scale_x";
constexpr const char *kScaleY = "scale_y";
constexpr const char *kDepthShade = "depth_shade";
constexpr const char *kAutoExpand = "auto_expand";
constexpr const char *kShowAdvanced = "show_advanced";

constexpr const char *kPosX = "pos_x";
constexpr const char *kPosY = "pos_y";
constexpr const char *kPosZ = "pos_z";
constexpr const char *kShearX = "shear_x";
constexpr const char *kShearY = "shear_y";
constexpr const char *kPivotX = "pivot_x";
constexpr const char *kPivotY = "pivot_y";
constexpr const char *kFov = "fov";
constexpr const char *kEdgeMode = "edge_mode";
constexpr const char *kSsaa = "ssaa_mode";
constexpr const char *kBackfaceCull = "backface_cull";

constexpr const char *kTlX = "corner_tl_x";
constexpr const char *kTlY = "corner_tl_y";
constexpr const char *kTrX = "corner_tr_x";
constexpr const char *kTrY = "corner_tr_y";
constexpr const char *kBrX = "corner_br_x";
constexpr const char *kBrY = "corner_br_y";
constexpr const char *kBlX = "corner_bl_x";
constexpr const char *kBlY = "corner_bl_y";

struct Transform3DSnapshot {
    FxTransform3DInput in{};
    int edgeMode = 0;
    int ssaaMode = 1;
    float depthShade = 0.0f;
};

struct Transform3DFilter {
    obs_source_t *source = nullptr;
    std::mutex configMutex;
    Transform3DSnapshot pending{};
    bool applyingPreset = false;

    std::atomic<uint32_t> baseW{0};
    std::atomic<uint32_t> baseH{0};
    std::atomic<uint32_t> outW{0};
    std::atomic<uint32_t> outH{0};

    gs_effect_t *effect = nullptr;
    gs_texrender_t *input = nullptr;
    gs_eparam_t *pInput = nullptr;
    gs_eparam_t *pRow0 = nullptr;
    gs_eparam_t *pRow1 = nullptr;
    gs_eparam_t *pRow2 = nullptr;
    gs_eparam_t *pDepth = nullptr;
    gs_eparam_t *pEdgeMode = nullptr;
    gs_eparam_t *pSsaaMode = nullptr;
    gs_eparam_t *pDepthShade = nullptr;
};

Transform3DSnapshot read_snapshot(obs_data_t *s)
{
    Transform3DSnapshot snap{};
    snap.in.mode = static_cast<int32_t>(obs_data_get_int(s, kMode));
    snap.in.pitch_deg = static_cast<float>(obs_data_get_double(s, kPitch));
    snap.in.yaw_deg = static_cast<float>(obs_data_get_double(s, kYaw));
    snap.in.roll_deg = static_cast<float>(obs_data_get_double(s, kRoll));
    snap.in.pos_x = static_cast<float>(obs_data_get_double(s, kPosX)) * 0.01f;
    snap.in.pos_y = static_cast<float>(obs_data_get_double(s, kPosY)) * 0.01f;
    snap.in.pos_z = static_cast<float>(obs_data_get_double(s, kPosZ)) * 0.01f;
    snap.in.scale_x = static_cast<float>(obs_data_get_double(s, kScaleX)) * 0.01f;
    snap.in.scale_y = static_cast<float>(obs_data_get_double(s, kScaleY)) * 0.01f;
    snap.in.shear_x = static_cast<float>(obs_data_get_double(s, kShearX)) * 0.01f;
    snap.in.shear_y = static_cast<float>(obs_data_get_double(s, kShearY)) * 0.01f;
    snap.in.pivot_x = static_cast<float>(obs_data_get_double(s, kPivotX)) * 0.01f;
    snap.in.pivot_y = static_cast<float>(obs_data_get_double(s, kPivotY)) * 0.01f;
    snap.in.fov_deg = static_cast<float>(obs_data_get_double(s, kFov));
    snap.in.corners_uv[0] = static_cast<float>(obs_data_get_double(s, kTlX)) * 0.01f;
    snap.in.corners_uv[1] = static_cast<float>(obs_data_get_double(s, kTlY)) * 0.01f;
    snap.in.corners_uv[2] = static_cast<float>(obs_data_get_double(s, kTrX)) * 0.01f;
    snap.in.corners_uv[3] = static_cast<float>(obs_data_get_double(s, kTrY)) * 0.01f;
    snap.in.corners_uv[4] = static_cast<float>(obs_data_get_double(s, kBrX)) * 0.01f;
    snap.in.corners_uv[5] = static_cast<float>(obs_data_get_double(s, kBrY)) * 0.01f;
    snap.in.corners_uv[6] = static_cast<float>(obs_data_get_double(s, kBlX)) * 0.01f;
    snap.in.corners_uv[7] = static_cast<float>(obs_data_get_double(s, kBlY)) * 0.01f;
    snap.in.backface_cull = obs_data_get_bool(s, kBackfaceCull);
    snap.in.auto_expand = obs_data_get_bool(s, kAutoExpand);
    snap.edgeMode = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kEdgeMode), 0, 3));
    snap.ssaaMode = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kSsaa), 0, 1));
    snap.depthShade = std::clamp(static_cast<float>(obs_data_get_double(s, kDepthShade)) * 0.01f, 0.0f, 1.0f);
    return snap;
}

void t3d_update(void *data, obs_data_t *s)
{
    auto *f = static_cast<Transform3DFilter *>(data);
    Transform3DSnapshot snap = read_snapshot(s);
    std::lock_guard<std::mutex> lk(f->configMutex);
    f->pending = snap;
}

void *t3d_create(obs_data_t *s, obs_source_t *source)
{
    auto *f = new Transform3DFilter();
    f->source = source;
    obs_enter_graphics();
    f->effect = load_effect_checked("shaders/transform3d.effect");
    if (f->effect) {
        f->pInput = gs_effect_get_param_by_name(f->effect, "fx_input");
        f->pRow0 = gs_effect_get_param_by_name(f->effect, "h_row0");
        f->pRow1 = gs_effect_get_param_by_name(f->effect, "h_row1");
        f->pRow2 = gs_effect_get_param_by_name(f->effect, "h_row2");
        f->pDepth = gs_effect_get_param_by_name(f->effect, "depth_row");
        f->pEdgeMode = gs_effect_get_param_by_name(f->effect, "edge_mode");
        f->pSsaaMode = gs_effect_get_param_by_name(f->effect, "ssaa_mode");
        f->pDepthShade = gs_effect_get_param_by_name(f->effect, "depth_shade");
    }
    obs_leave_graphics();
    t3d_update(f, s);
    return f;
}

void t3d_destroy(void *data)
{
    auto *f = static_cast<Transform3DFilter *>(data);
    obs_enter_graphics();
    gs_effect_destroy(f->effect);
    destroy_target(f->input);
    obs_leave_graphics();
    delete f;
}

void t3d_defaults(obs_data_t *s)
{
    obs_data_set_default_int(s, kPreset, 0);
    obs_data_set_default_int(s, kMode, 0);
    obs_data_set_default_double(s, kPitch, 0.0);
    obs_data_set_default_double(s, kYaw, 0.0);
    obs_data_set_default_double(s, kRoll, 0.0);
    obs_data_set_default_double(s, kScaleX, 100.0);
    obs_data_set_default_double(s, kScaleY, 100.0);
    obs_data_set_default_double(s, kDepthShade, 0.0);
    obs_data_set_default_bool(s, kAutoExpand, true);
    obs_data_set_default_bool(s, kShowAdvanced, false);

    obs_data_set_default_double(s, kPosX, 0.0);
    obs_data_set_default_double(s, kPosY, 0.0);
    obs_data_set_default_double(s, kPosZ, 0.0);
    obs_data_set_default_double(s, kShearX, 0.0);
    obs_data_set_default_double(s, kShearY, 0.0);
    obs_data_set_default_double(s, kPivotX, 50.0);
    obs_data_set_default_double(s, kPivotY, 50.0);
    obs_data_set_default_double(s, kFov, 55.0);
    obs_data_set_default_int(s, kEdgeMode, 0);
    obs_data_set_default_int(s, kSsaa, 1);
    obs_data_set_default_bool(s, kBackfaceCull, true);

    obs_data_set_default_double(s, kTlX, 0.0);
    obs_data_set_default_double(s, kTlY, 0.0);
    obs_data_set_default_double(s, kTrX, 100.0);
    obs_data_set_default_double(s, kTrY, 0.0);
    obs_data_set_default_double(s, kBrX, 100.0);
    obs_data_set_default_double(s, kBrY, 100.0);
    obs_data_set_default_double(s, kBlX, 0.0);
    obs_data_set_default_double(s, kBlY, 100.0);
}

void update_visibility(obs_properties_t *props, obs_data_t *s)
{
    const int mode = static_cast<int>(obs_data_get_int(s, kMode));
    const bool isPin = (mode == 2);
    const bool isPersp = (mode == 0);
    const bool showAdv = obs_data_get_bool(s, kShowAdvanced);

    auto setVis = [props](const char *name, bool v) {
        if (obs_property_t *p = obs_properties_get(props, name))
            obs_property_set_visible(p, v);
    };

    setVis(kPitch, !isPin);
    setVis(kYaw, !isPin);
    setVis(kRoll, !isPin);
    setVis(kScaleX, !isPin);
    setVis(kScaleY, !isPin);
    setVis(kDepthShade, isPersp);
    setVis("corner_pin_group", isPin);
    setVis("advanced_group", showAdv);

    if (obs_property_t *gp = obs_properties_get(props, "advanced_group")) {
        if (obs_properties_t *adv = obs_property_group_content(gp)) {
            auto setAdv = [adv](const char *name, bool v) {
                if (obs_property_t *p = obs_properties_get(adv, name))
                    obs_property_set_visible(p, v);
            };
            setAdv(kPosX, !isPin);
            setAdv(kPosY, !isPin);
            setAdv(kPosZ, isPersp);
            setAdv(kShearX, !isPin);
            setAdv(kShearY, !isPin);
            setAdv(kPivotX, !isPin);
            setAdv(kPivotY, !isPin);
            setAdv(kFov, isPersp);
        }
    }
}

bool on_preset_changed(void *priv, obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    auto *f = static_cast<Transform3DFilter *>(priv);
    const uint32_t id = static_cast<uint32_t>(obs_data_get_int(s, kPreset));
    if (id == 0)
        return false;
    FxTransform3DPreset p{};
    if (!fx_transform3d_get_preset(id, &p))
        return false;

    f->applyingPreset = true;
    obs_data_set_int(s, kMode, p.mode);
    obs_data_set_double(s, kPitch, p.pitch_deg);
    obs_data_set_double(s, kYaw, p.yaw_deg);
    obs_data_set_double(s, kRoll, p.roll_deg);
    obs_data_set_double(s, kPosX, p.pos_x * 100.0);
    obs_data_set_double(s, kPosY, p.pos_y * 100.0);
    obs_data_set_double(s, kPosZ, p.pos_z * 100.0);
    obs_data_set_double(s, kScaleX, p.scale_x * 100.0);
    obs_data_set_double(s, kScaleY, p.scale_y * 100.0);
    obs_data_set_double(s, kShearX, p.shear_x * 100.0);
    obs_data_set_double(s, kShearY, p.shear_y * 100.0);
    obs_data_set_double(s, kFov, p.fov_deg);
    obs_data_set_double(s, kDepthShade, p.depth_shade * 100.0);
    obs_data_set_bool(s, kBackfaceCull, p.backface_cull);
    obs_data_set_bool(s, kAutoExpand, p.auto_expand);
    obs_data_set_double(s, kTlX, 0.0);
    obs_data_set_double(s, kTlY, 0.0);
    obs_data_set_double(s, kTrX, 100.0);
    obs_data_set_double(s, kTrY, 0.0);
    obs_data_set_double(s, kBrX, 100.0);
    obs_data_set_double(s, kBrY, 100.0);
    obs_data_set_double(s, kBlX, 0.0);
    obs_data_set_double(s, kBlY, 100.0);
    f->applyingPreset = false;

    update_visibility(props, s);
    return true;
}

bool on_vis_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    update_visibility(props, s);
    return true;
}

obs_properties_t *t3d_properties(void *data)
{
    obs_properties_t *props = obs_properties_create();
    obs_property_t *preset = obs_properties_add_list(props, kPreset, obs_module_text("Common.Preset"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Common.Preset.Custom"), 0);
    obs_property_list_add_int(preset, obs_module_text("Transform3D.Preset.LeftMonitor"), 1);
    obs_property_list_add_int(preset, obs_module_text("Transform3D.Preset.RightMonitor"), 2);
    obs_property_list_add_int(preset, obs_module_text("Transform3D.Preset.FloatingCard"), 3);
    obs_property_list_add_int(preset, obs_module_text("Transform3D.Preset.Tabletop"), 4);
    obs_property_list_add_int(preset, obs_module_text("Transform3D.Preset.Isometric"), 5);
    obs_property_list_add_int(preset, obs_module_text("Transform3D.Preset.FlipH"), 6);
    obs_property_list_add_int(preset, obs_module_text("Transform3D.Preset.Reset"), 7);
    obs_property_set_modified_callback2(preset, on_preset_changed, data);

    obs_property_t *mode = obs_properties_add_list(props, kMode, obs_module_text("Transform3D.Mode"),
                                                   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(mode, obs_module_text("Transform3D.Mode.Perspective"), 0);
    obs_property_list_add_int(mode, obs_module_text("Transform3D.Mode.Orthographic"), 1);
    obs_property_list_add_int(mode, obs_module_text("Transform3D.Mode.CornerPin"), 2);
    obs_property_set_modified_callback(mode, on_vis_changed);

    obs_properties_add_float_slider(props, kPitch, obs_module_text("Transform3D.Pitch"), -180.0, 180.0, 0.5);
    obs_properties_add_float_slider(props, kYaw, obs_module_text("Transform3D.Yaw"), -180.0, 180.0, 0.5);
    obs_properties_add_float_slider(props, kRoll, obs_module_text("Transform3D.Roll"), -180.0, 180.0, 0.5);
    obs_properties_add_float_slider(props, kScaleX, obs_module_text("Transform3D.ScaleX"), 10.0, 400.0, 1.0);
    obs_properties_add_float_slider(props, kScaleY, obs_module_text("Transform3D.ScaleY"), 10.0, 400.0, 1.0);
    obs_properties_add_float_slider(props, kDepthShade, obs_module_text("Transform3D.DepthShade"), 0.0, 100.0, 1.0);
    obs_properties_add_bool(props, kAutoExpand, obs_module_text("Transform3D.AutoExpand"));

    obs_properties_t *pin = obs_properties_create();
    obs_properties_add_float_slider(pin, kTlX, obs_module_text("Transform3D.CornerTLX"), -50.0, 150.0, 0.2);
    obs_properties_add_float_slider(pin, kTlY, obs_module_text("Transform3D.CornerTLY"), -50.0, 150.0, 0.2);
    obs_properties_add_float_slider(pin, kTrX, obs_module_text("Transform3D.CornerTRX"), -50.0, 150.0, 0.2);
    obs_properties_add_float_slider(pin, kTrY, obs_module_text("Transform3D.CornerTRY"), -50.0, 150.0, 0.2);
    obs_properties_add_float_slider(pin, kBrX, obs_module_text("Transform3D.CornerBRX"), -50.0, 150.0, 0.2);
    obs_properties_add_float_slider(pin, kBrY, obs_module_text("Transform3D.CornerBRY"), -50.0, 150.0, 0.2);
    obs_properties_add_float_slider(pin, kBlX, obs_module_text("Transform3D.CornerBLX"), -50.0, 150.0, 0.2);
    obs_properties_add_float_slider(pin, kBlY, obs_module_text("Transform3D.CornerBLY"), -50.0, 150.0, 0.2);
    obs_properties_add_group(props, "corner_pin_group", obs_module_text("Transform3D.CornerPinGroup"),
                             OBS_GROUP_NORMAL, pin);

    obs_property_t *showAdv = obs_properties_add_bool(props, kShowAdvanced,
                                                      obs_module_text("Common.ShowAdvanced"));
    obs_property_set_modified_callback(showAdv, on_vis_changed);

    obs_properties_t *adv = obs_properties_create();
    obs_properties_add_float_slider(adv, kPosX, obs_module_text("Transform3D.PosX"), -100.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kPosY, obs_module_text("Transform3D.PosY"), -100.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kPosZ, obs_module_text("Transform3D.PosZ"), -80.0, 200.0, 1.0);
    obs_properties_add_float_slider(adv, kShearX, obs_module_text("Transform3D.ShearX"), -100.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kShearY, obs_module_text("Transform3D.ShearY"), -100.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kPivotX, obs_module_text("Transform3D.PivotX"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kPivotY, obs_module_text("Transform3D.PivotY"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kFov, obs_module_text("Transform3D.FOV"), 10.0, 130.0, 1.0);

    obs_property_t *em = obs_properties_add_list(adv, kEdgeMode, obs_module_text("Transform3D.EdgeMode"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(em, obs_module_text("Transform3D.Edge.TransparentAA"), 0);
    obs_property_list_add_int(em, obs_module_text("Transform3D.Edge.Clamp"), 1);
    obs_property_list_add_int(em, obs_module_text("Transform3D.Edge.Mirror"), 2);
    obs_property_list_add_int(em, obs_module_text("Transform3D.Edge.Tile"), 3);

    obs_property_t *ss = obs_properties_add_list(adv, kSsaa, obs_module_text("Transform3D.Quality"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(ss, obs_module_text("Transform3D.Quality.Bilinear"), 0);
    obs_property_list_add_int(ss, obs_module_text("Transform3D.Quality.SSAA4"), 1);

    obs_properties_add_bool(adv, kBackfaceCull, obs_module_text("Transform3D.BackfaceCull"));
    obs_properties_add_group(props, "advanced_group", obs_module_text("Common.AdvancedGroup"),
                             OBS_GROUP_NORMAL, adv);

    return props;
}

void t3d_tick(void *data, float)
{
    auto *f = static_cast<Transform3DFilter *>(data);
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

    Transform3DSnapshot snap;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        snap = f->pending;
    }
    snap.in.width = w;
    snap.in.height = h;
    FxTransform3DPlan plan{};
    if (fx_solve_transform3d(&snap.in, &plan) && plan.valid) {
        f->outW.store(plan.out_width, std::memory_order_relaxed);
        f->outH.store(plan.out_height, std::memory_order_relaxed);
    } else {
        f->outW.store(w, std::memory_order_relaxed);
        f->outH.store(h, std::memory_order_relaxed);
    }
}

uint32_t t3d_get_width(void *data)
{
    auto *f = static_cast<Transform3DFilter *>(data);
    return f->outW.load(std::memory_order_relaxed);
}

uint32_t t3d_get_height(void *data)
{
    auto *f = static_cast<Transform3DFilter *>(data);
    return f->outH.load(std::memory_order_relaxed);
}

enum gs_color_space t3d_get_color_space(void *data, size_t count,
                                        const enum gs_color_space *preferred)
{
    auto *f = static_cast<Transform3DFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void t3d_render(void *data, gs_effect_t *)
{
    auto *f = static_cast<Transform3DFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t bw = target ? obs_source_get_base_width(target) : 0;
    const uint32_t bh = target ? obs_source_get_base_height(target) : 0;
    f->baseW.store(bw, std::memory_order_relaxed);
    f->baseH.store(bh, std::memory_order_relaxed);

    if (bw == 0 || bh == 0 || !f->effect) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    Transform3DSnapshot snap;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        snap = f->pending;
    }
    snap.in.width = bw;
    snap.in.height = bh;
    FxTransform3DPlan plan{};
    if (!fx_solve_transform3d(&snap.in, &plan) || !plan.valid || plan.is_identity) {
        f->outW.store(bw, std::memory_order_relaxed);
        f->outH.store(bh, std::memory_order_relaxed);
        obs_source_skip_video_filter(f->source);
        return;
    }

    f->outW.store(plan.out_width, std::memory_order_relaxed);
    f->outH.store(plan.out_height, std::memory_order_relaxed);

    if (plan.culled)
        return;

    const enum gs_color_format fmt = pick_target_format(t3d_get_color_space(f, 0, nullptr));
    if (!capture_filter_input(f->source, f->input, bw, bh, fmt))
        return;
    gs_texture_t *srcTex = gs_texrender_get_texture(f->input);
    if (!srcTex)
        return;

    vec4 r0 = {plan.h_inv_row0[0], plan.h_inv_row0[1], plan.h_inv_row0[2], 0.0f};
    vec4 r1 = {plan.h_inv_row1[0], plan.h_inv_row1[1], plan.h_inv_row1[2], 0.0f};
    vec4 r2 = {plan.h_inv_row2[0], plan.h_inv_row2[1], plan.h_inv_row2[2], 0.0f};
    vec4 dr = {plan.depth_row[0], plan.depth_row[1], plan.depth_row[2], 0.0f};

    gs_effect_set_texture(f->pInput, srcTex);
    gs_effect_set_vec4(f->pRow0, &r0);
    gs_effect_set_vec4(f->pRow1, &r1);
    gs_effect_set_vec4(f->pRow2, &r2);
    gs_effect_set_vec4(f->pDepth, &dr);
    gs_effect_set_int(f->pEdgeMode, snap.edgeMode);
    gs_effect_set_int(f->pSsaaMode, snap.ssaaMode);
    gs_effect_set_float(f->pDepthShade, (snap.in.mode == 0) ? snap.depthShade : 0.0f);

    while (gs_effect_loop(f->effect, "Draw"))
        gs_draw_sprite(srcTex, 0, plan.out_width, plan.out_height);
}

} // namespace

void register_plexus_fx_transform3d_filter()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("Transform3D.Name"); };
    info.create = t3d_create;
    info.destroy = t3d_destroy;
    info.update = t3d_update;
    info.get_defaults = t3d_defaults;
    info.get_properties = t3d_properties;
    info.video_tick = t3d_tick;
    info.video_render = t3d_render;
    info.get_width = t3d_get_width;
    info.get_height = t3d_get_height;
    info.video_get_color_space = t3d_get_color_space;
    obs_register_source(&info);
}
