#include "ShapeMaskFilter.hpp"
#include "FxCommon.hpp"
#include "fx_ffi.h"

#include <graphics/image-file.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>

namespace {

using namespace plexus::fx;

constexpr const char *kSourceId = "plexus_fx_shape_mask_filter";
constexpr const char *kPreset = "quick_preset";
constexpr const char *kMaskAction = "mask_action";
constexpr const char *kShape = "shape_type";
constexpr const char *kWidthPct = "width_pct";
constexpr const char *kHeightPct = "height_pct";
constexpr const char *kCornerPct = "corner_pct";
constexpr const char *kFeatherPx = "feather_px";
constexpr const char *kInvert = "invert";
constexpr const char *kShowAdvanced = "show_advanced";

constexpr const char *kCenterX = "center_x";
constexpr const char *kCenterY = "center_y";
constexpr const char *kLockAspect = "lock_aspect";
constexpr const char *kRotation = "rotation_deg";
constexpr const char *kSquircleN = "squircle_n";
constexpr const char *kSides = "poly_sides";
constexpr const char *kStarInner = "star_inner";
constexpr const char *kWipeAngle = "wipe_angle";
constexpr const char *kOpacity = "opacity";
constexpr const char *kPerCorner = "per_corner";
constexpr const char *kCornerTL = "corner_tl";
constexpr const char *kCornerTR = "corner_tr";
constexpr const char *kCornerBR = "corner_br";
constexpr const char *kCornerBL = "corner_bl";

constexpr const char *kDynSource = "dyn_source";
constexpr const char *kMaskImagePath = "mask_image_path";
constexpr const char *kDynChannel = "dyn_channel";
constexpr const char *kDynFit = "dyn_fit";
constexpr const char *kDynThreshold = "dyn_threshold";
constexpr const char *kDynContrast = "dyn_contrast";
constexpr const char *kDynFeather = "dyn_feather_px";

constexpr const char *kAdjBrightness = "adj_brightness";
constexpr const char *kAdjContrast = "adj_contrast";
constexpr const char *kAdjSaturation = "adj_saturation";
constexpr const char *kAdjHue = "adj_hue_deg";
constexpr const char *kAdjTintColor = "adj_tint_color";
constexpr const char *kAdjTintStrength = "adj_tint_strength";

struct ShapeMaskSnapshot {
    int maskAction = 0;
    int shape = 0;
    float centerX = 0.5f;
    float centerY = 0.5f;
    float widthPct = 1.0f;
    float heightPct = 1.0f;
    bool lockAspect = false;
    float rotationDeg = 0.0f;
    float cornerPct = 14.0f;
    bool perCorner = false;
    float cornerTL = 14.0f;
    float cornerTR = 14.0f;
    float cornerBR = 14.0f;
    float cornerBL = 14.0f;
    float squircleN = 4.0f;
    int sides = 6;
    float starInner = 0.5f;
    float featherPx = 1.5f;
    float wipeAngleDeg = 90.0f;
    bool invert = false;
    float opacity = 1.0f;
    std::string dynSource;
    std::string maskImagePath;
    int dynChannel = 0;
    int dynFit = 0;
    float dynThreshold = 0.5f;
    float dynContrast = 1.0f;
    float dynFeatherPx = 0.0f;
    float adjBrightness = 0.0f;
    float adjContrast = 0.0f;
    float adjSaturation = 0.0f;
    float adjHueDeg = 0.0f;
    uint32_t adjTintColor = 0xFFFFA03C;
    float adjTintStrength = 0.0f;
};

struct ShapeMaskFilter {
    obs_source_t *source = nullptr;
    std::mutex configMutex;
    ShapeMaskSnapshot pending{};
    bool imageDirty = false;
    std::string desiredImagePath;

    std::atomic<uint32_t> width{0};
    std::atomic<uint32_t> height{0};
    std::atomic<uint64_t> pendingAnimNs{0};

    // Graphics-thread-only image file mask state
    gs_image_file_ex_t maskImg{};
    bool maskImgValid = false;
    std::string loadedImagePath;

    gs_effect_t *effect = nullptr;
    gs_texrender_t *input = nullptr;
    gs_texrender_t *dynRender = nullptr;

    gs_eparam_t *pInput = nullptr;
    gs_eparam_t *pMaskTex = nullptr;
    gs_eparam_t *pShape = nullptr;
    gs_eparam_t *pFrameSize = nullptr;
    gs_eparam_t *pCenter = nullptr;
    gs_eparam_t *pHalf = nullptr;
    gs_eparam_t *pRot = nullptr;
    gs_eparam_t *pCorners = nullptr;
    gs_eparam_t *pSquircle = nullptr;
    gs_eparam_t *pSides = nullptr;
    gs_eparam_t *pStarInner = nullptr;
    gs_eparam_t *pFeather = nullptr;
    gs_eparam_t *pWipeAngle = nullptr;
    gs_eparam_t *pInvert = nullptr;
    gs_eparam_t *pOpacity = nullptr;
    gs_eparam_t *pDynChannel = nullptr;
    gs_eparam_t *pDynFit = nullptr;
    gs_eparam_t *pDynTexSize = nullptr;
    gs_eparam_t *pDynThreshold = nullptr;
    gs_eparam_t *pDynContrast = nullptr;
    gs_eparam_t *pDynFeather = nullptr;
    gs_eparam_t *pMaskAction = nullptr;
    gs_eparam_t *pAdjBrightness = nullptr;
    gs_eparam_t *pAdjContrast = nullptr;
    gs_eparam_t *pAdjSaturation = nullptr;
    gs_eparam_t *pAdjHueRad = nullptr;
    gs_eparam_t *pAdjTint = nullptr;
};

ShapeMaskSnapshot read_snapshot(obs_data_t *s)
{
    ShapeMaskSnapshot c;
    c.maskAction = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kMaskAction), 0, 1));
    c.shape = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kShape), 0, 8));
    c.centerX = static_cast<float>(obs_data_get_double(s, kCenterX)) * 0.01f;
    c.centerY = static_cast<float>(obs_data_get_double(s, kCenterY)) * 0.01f;
    c.widthPct = static_cast<float>(obs_data_get_double(s, kWidthPct)) * 0.01f;
    c.heightPct = static_cast<float>(obs_data_get_double(s, kHeightPct)) * 0.01f;
    c.lockAspect = obs_data_get_bool(s, kLockAspect);
    c.rotationDeg = static_cast<float>(obs_data_get_double(s, kRotation));
    c.cornerPct = static_cast<float>(obs_data_get_double(s, kCornerPct));
    c.perCorner = obs_data_get_bool(s, kPerCorner);
    c.cornerTL = static_cast<float>(obs_data_get_double(s, kCornerTL));
    c.cornerTR = static_cast<float>(obs_data_get_double(s, kCornerTR));
    c.cornerBR = static_cast<float>(obs_data_get_double(s, kCornerBR));
    c.cornerBL = static_cast<float>(obs_data_get_double(s, kCornerBL));
    c.squircleN = static_cast<float>(obs_data_get_double(s, kSquircleN));
    c.sides = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kSides), 3, 12));
    c.starInner = std::clamp(static_cast<float>(obs_data_get_double(s, kStarInner)) * 0.01f, 0.1f, 0.95f);
    c.featherPx = std::max(0.0f, static_cast<float>(obs_data_get_double(s, kFeatherPx)));
    c.wipeAngleDeg = static_cast<float>(obs_data_get_double(s, kWipeAngle));
    c.invert = obs_data_get_bool(s, kInvert);
    c.opacity = std::clamp(static_cast<float>(obs_data_get_double(s, kOpacity)) * 0.01f, 0.0f, 1.0f);
    const char *ds = obs_data_get_string(s, kDynSource);
    c.dynSource = ds ? ds : "";
    const char *ip = obs_data_get_string(s, kMaskImagePath);
    c.maskImagePath = ip ? ip : "";
    c.dynChannel = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kDynChannel), 0, 4));
    c.dynFit = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kDynFit), 0, 2));
    c.dynThreshold = std::clamp(static_cast<float>(obs_data_get_double(s, kDynThreshold)) * 0.01f, 0.0f, 1.0f);
    c.dynContrast = std::clamp(static_cast<float>(obs_data_get_double(s, kDynContrast)), 0.1f, 10.0f);
    c.dynFeatherPx = std::max(0.0f, static_cast<float>(obs_data_get_double(s, kDynFeather)));
    c.adjBrightness = std::clamp(static_cast<float>(obs_data_get_double(s, kAdjBrightness)), -100.0f, 100.0f);
    c.adjContrast = std::clamp(static_cast<float>(obs_data_get_double(s, kAdjContrast)), -100.0f, 100.0f);
    c.adjSaturation = std::clamp(static_cast<float>(obs_data_get_double(s, kAdjSaturation)), -100.0f, 100.0f);
    c.adjHueDeg = std::clamp(static_cast<float>(obs_data_get_double(s, kAdjHue)), -180.0f, 180.0f);
    c.adjTintColor = static_cast<uint32_t>(obs_data_get_int(s, kAdjTintColor));
    c.adjTintStrength = std::clamp(static_cast<float>(obs_data_get_double(s, kAdjTintStrength)) * 0.01f, 0.0f, 1.0f);
    return c;
}

void sync_image_on_gfx(ShapeMaskFilter *f, bool wantImage)
{
    if (!wantImage) {
        if (f->maskImgValid || !f->loadedImagePath.empty()) {
            gs_image_file_ex_free(&f->maskImg);
            f->maskImg = {};
            f->maskImgValid = false;
            f->loadedImagePath.clear();
            f->pendingAnimNs.store(0, std::memory_order_relaxed);
        }
        return;
    }

    bool dirty = false;
    std::string desired;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        dirty = f->imageDirty;
        desired = f->desiredImagePath;
        f->imageDirty = false;
    }

    if (dirty || desired != f->loadedImagePath) {
        gs_image_file_ex_free(&f->maskImg);
        f->maskImg = {};
        f->maskImgValid = false;
        f->loadedImagePath = desired;
        f->pendingAnimNs.store(0, std::memory_order_relaxed);

        if (!desired.empty()) {
            gs_image_file_ex_init(&f->maskImg, desired.c_str(), GS_IMAGE_ALPHA_STRAIGHT);
            if (f->maskImg.loaded) {
                gs_image_file_ex_init_texture(&f->maskImg);
                f->maskImgValid =
                    (f->maskImg.texture != nullptr && f->maskImg.cx > 0 && f->maskImg.cy > 0);
            }
            if (!f->maskImgValid) {
                blog(LOG_WARNING, "[obs-plexus-fx] Failed to load mask image: %s",
                     desired.c_str());
                gs_image_file_ex_free(&f->maskImg);
                f->maskImg = {};
            }
        }
        return;
    }

    if (f->maskImgValid && f->maskImg.is_animated_gif) {
        const uint64_t dtNs = f->pendingAnimNs.exchange(0, std::memory_order_relaxed);
        if (dtNs > 0 && gs_image_file_ex_tick(&f->maskImg, dtNs))
            gs_image_file_ex_update_texture(&f->maskImg);
    }
}

void sm_update(void *data, obs_data_t *s)
{
    auto *f = static_cast<ShapeMaskFilter *>(data);
    ShapeMaskSnapshot snap = read_snapshot(s);
    std::lock_guard<std::mutex> lk(f->configMutex);
    if (snap.maskImagePath != f->desiredImagePath) {
        f->desiredImagePath = snap.maskImagePath;
        f->imageDirty = true;
    }
    f->pending = std::move(snap);
}

void *sm_create(obs_data_t *s, obs_source_t *source)
{
    auto *f = new ShapeMaskFilter();
    f->source = source;
    obs_enter_graphics();
    f->effect = load_effect_checked("shaders/shape_mask.effect");
    if (f->effect) {
        auto *e = f->effect;
        f->pInput = gs_effect_get_param_by_name(e, "fx_input");
        f->pMaskTex = gs_effect_get_param_by_name(e, "mask_tex");
        f->pShape = gs_effect_get_param_by_name(e, "shape_type");
        f->pFrameSize = gs_effect_get_param_by_name(e, "frame_size");
        f->pCenter = gs_effect_get_param_by_name(e, "shape_center");
        f->pHalf = gs_effect_get_param_by_name(e, "shape_half");
        f->pRot = gs_effect_get_param_by_name(e, "rotation_rad");
        f->pCorners = gs_effect_get_param_by_name(e, "corner_radii");
        f->pSquircle = gs_effect_get_param_by_name(e, "squircle_n");
        f->pSides = gs_effect_get_param_by_name(e, "poly_sides");
        f->pStarInner = gs_effect_get_param_by_name(e, "star_inner");
        f->pFeather = gs_effect_get_param_by_name(e, "feather_px");
        f->pWipeAngle = gs_effect_get_param_by_name(e, "wipe_angle_rad");
        f->pInvert = gs_effect_get_param_by_name(e, "invert_mask");
        f->pOpacity = gs_effect_get_param_by_name(e, "global_opacity");
        f->pDynChannel = gs_effect_get_param_by_name(e, "dyn_channel");
        f->pDynFit = gs_effect_get_param_by_name(e, "dyn_fit");
        f->pDynTexSize = gs_effect_get_param_by_name(e, "dyn_tex_size");
        f->pDynThreshold = gs_effect_get_param_by_name(e, "dyn_threshold");
        f->pDynContrast = gs_effect_get_param_by_name(e, "dyn_contrast");
        f->pDynFeather = gs_effect_get_param_by_name(e, "dyn_feather_px");
        f->pMaskAction = gs_effect_get_param_by_name(e, "mask_action");
        f->pAdjBrightness = gs_effect_get_param_by_name(e, "adj_brightness");
        f->pAdjContrast = gs_effect_get_param_by_name(e, "adj_contrast");
        f->pAdjSaturation = gs_effect_get_param_by_name(e, "adj_saturation");
        f->pAdjHueRad = gs_effect_get_param_by_name(e, "adj_hue_rad");
        f->pAdjTint = gs_effect_get_param_by_name(e, "adj_tint");
    }
    obs_leave_graphics();
    sm_update(f, s);
    return f;
}

void sm_destroy(void *data)
{
    auto *f = static_cast<ShapeMaskFilter *>(data);
    obs_enter_graphics();
    gs_image_file_ex_free(&f->maskImg);
    f->maskImg = {};
    f->maskImgValid = false;
    gs_effect_destroy(f->effect);
    destroy_target(f->input);
    destroy_target(f->dynRender);
    obs_leave_graphics();
    delete f;
}

void sm_defaults(obs_data_t *s)
{
    obs_data_set_default_int(s, kPreset, 0);
    obs_data_set_default_int(s, kMaskAction, 0);
    obs_data_set_default_int(s, kShape, 0);
    obs_data_set_default_double(s, kWidthPct, 100.0);
    obs_data_set_default_double(s, kHeightPct, 100.0);
    obs_data_set_default_double(s, kCornerPct, 14.0);
    obs_data_set_default_double(s, kFeatherPx, 1.5);
    obs_data_set_default_bool(s, kInvert, false);
    obs_data_set_default_bool(s, kShowAdvanced, false);

    obs_data_set_default_double(s, kCenterX, 50.0);
    obs_data_set_default_double(s, kCenterY, 50.0);
    obs_data_set_default_bool(s, kLockAspect, false);
    obs_data_set_default_double(s, kRotation, 0.0);
    obs_data_set_default_double(s, kSquircleN, 4.2);
    obs_data_set_default_int(s, kSides, 6);
    obs_data_set_default_double(s, kStarInner, 48.0);
    obs_data_set_default_double(s, kWipeAngle, 90.0);
    obs_data_set_default_double(s, kOpacity, 100.0);
    obs_data_set_default_bool(s, kPerCorner, false);
    obs_data_set_default_double(s, kCornerTL, 14.0);
    obs_data_set_default_double(s, kCornerTR, 14.0);
    obs_data_set_default_double(s, kCornerBR, 14.0);
    obs_data_set_default_double(s, kCornerBL, 14.0);

    obs_data_set_default_int(s, kDynChannel, 0);
    obs_data_set_default_int(s, kDynFit, 1);
    obs_data_set_default_double(s, kDynThreshold, 50.0);
    obs_data_set_default_double(s, kDynContrast, 1.0);
    obs_data_set_default_double(s, kDynFeather, 0.0);

    obs_data_set_default_double(s, kAdjBrightness, -50.0);
    obs_data_set_default_double(s, kAdjContrast, 0.0);
    obs_data_set_default_double(s, kAdjSaturation, -35.0);
    obs_data_set_default_double(s, kAdjHue, 0.0);
    obs_data_set_default_int(s, kAdjTintColor, argb_to_obs_abgr(0xFF3CA0FF));
    obs_data_set_default_double(s, kAdjTintStrength, 0.0);
}

void update_visibility(obs_properties_t *props, obs_data_t *s)
{
    const int action = static_cast<int>(obs_data_get_int(s, kMaskAction));
    const int shape = static_cast<int>(obs_data_get_int(s, kShape));
    const bool isDyn = (shape == 6);
    const bool isImg = (shape == 8);
    const bool isTexMask = (isDyn || isImg);
    const bool isWipe = (shape == 5);
    const bool isRect = (shape == 0);
    const bool isSquircle = (shape == 2);
    const bool isPoly = (shape == 3);
    const bool isStar = (shape == 4);
    const bool showAdv = obs_data_get_bool(s, kShowAdvanced);
    const bool perCorner = obs_data_get_bool(s, kPerCorner);

    auto setVis = [props](const char *n, bool v) {
        if (obs_property_t *p = obs_properties_get(props, n))
            obs_property_set_visible(p, v);
    };

    setVis(kWidthPct, !isTexMask && !isWipe);
    setVis(kHeightPct, !isTexMask && !isWipe);
    setVis(kCornerPct, isRect || isPoly || isStar);
    setVis(kFeatherPx, !isTexMask);
    setVis("dyn_group", isTexMask);
    setVis("adjust_group", action == 1);
    setVis("advanced_group", showAdv && !isTexMask);

    if (obs_property_t *gp = obs_properties_get(props, "dyn_group")) {
        if (obs_properties_t *dyn = obs_property_group_content(gp)) {
            if (obs_property_t *p = obs_properties_get(dyn, kDynSource))
                obs_property_set_visible(p, isDyn);
            if (obs_property_t *p = obs_properties_get(dyn, kMaskImagePath))
                obs_property_set_visible(p, isImg);
        }
    }

    if (obs_property_t *gp = obs_properties_get(props, "advanced_group")) {
        if (obs_properties_t *adv = obs_property_group_content(gp)) {
            auto setAdv = [adv](const char *n, bool v) {
                if (obs_property_t *p = obs_properties_get(adv, n))
                    obs_property_set_visible(p, v);
            };
            setAdv(kLockAspect, !isWipe);
            setAdv(kRotation, !isWipe);
            setAdv(kSquircleN, isSquircle);
            setAdv(kSides, isPoly || isStar);
            setAdv(kStarInner, isStar);
            setAdv(kWipeAngle, isWipe);
            setAdv(kPerCorner, isRect);
            setAdv(kCornerTL, isRect && perCorner);
            setAdv(kCornerTR, isRect && perCorner);
            setAdv(kCornerBR, isRect && perCorner);
            setAdv(kCornerBL, isRect && perCorner);
        }
    }
}

bool on_preset_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    const uint32_t id = static_cast<uint32_t>(obs_data_get_int(s, kPreset));
    if (id == 0)
        return false;
    FxShapeMaskPreset p{};
    if (!fx_shape_mask_get_preset(id, &p))
        return false;
    obs_data_set_int(s, kMaskAction, p.mask_action);
    obs_data_set_int(s, kShape, p.shape);
    obs_data_set_double(s, kCenterX, p.center_x);
    obs_data_set_double(s, kCenterY, p.center_y);
    obs_data_set_double(s, kWidthPct, p.width_pct);
    obs_data_set_double(s, kHeightPct, p.height_pct);
    obs_data_set_bool(s, kLockAspect, p.lock_aspect);
    obs_data_set_double(s, kRotation, p.rotation_deg);
    obs_data_set_double(s, kCornerPct, p.corner_pct);
    obs_data_set_bool(s, kPerCorner, false);
    obs_data_set_double(s, kSquircleN, p.squircle_n);
    obs_data_set_int(s, kSides, p.sides);
    obs_data_set_double(s, kStarInner, p.star_inner * 100.0);
    obs_data_set_double(s, kFeatherPx, p.feather_px);
    obs_data_set_double(s, kWipeAngle, p.angle_deg);
    obs_data_set_bool(s, kInvert, p.invert);
    if (p.mask_action == 1) {
        obs_data_set_double(s, kAdjBrightness, p.adj_brightness);
        obs_data_set_double(s, kAdjContrast, p.adj_contrast);
        obs_data_set_double(s, kAdjSaturation, p.adj_saturation);
        obs_data_set_double(s, kAdjHue, p.adj_hue_deg);
    }
    update_visibility(props, s);
    return true;
}

bool on_vis_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    update_visibility(props, s);
    return true;
}

obs_properties_t *sm_properties(void *)
{
    obs_properties_t *props = obs_properties_create();
    obs_property_t *preset = obs_properties_add_list(props, kPreset, obs_module_text("Common.Preset"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Common.Preset.Custom"), 0);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.RoundedCard"), 1);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.CircleAvatar"), 2);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.Squircle"), 3);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.HexBadge"), 4);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.Cinema"), 5);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.BottomFade"), 6);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.OvalVignette"), 7);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.HeartAvatar"), 8);
    obs_property_list_add_int(preset, obs_module_text("ShapeMask.Preset.SpotlightDim"), 9);
    obs_property_set_modified_callback(preset, on_preset_changed);

    obs_property_t *act = obs_properties_add_list(props, kMaskAction, obs_module_text("ShapeMask.MaskAction"),
                                                  OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(act, obs_module_text("ShapeMask.Action.AlphaCutout"), 0);
    obs_property_list_add_int(act, obs_module_text("ShapeMask.Action.Adjustment"), 1);
    obs_property_set_modified_callback(act, on_vis_changed);

    obs_property_t *shape = obs_properties_add_list(props, kShape, obs_module_text("ShapeMask.Shape"),
                                                    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.RoundedRect"), 0);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.CircleEllipse"), 1);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.Squircle"), 2);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.Polygon"), 3);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.Star"), 4);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.Heart"), 7);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.GradientWipe"), 5);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.DynamicSource"), 6);
    obs_property_list_add_int(shape, obs_module_text("ShapeMask.Shape.ImageFile"), 8);
    obs_property_set_modified_callback(shape, on_vis_changed);

    obs_properties_add_float_slider(props, kWidthPct, obs_module_text("ShapeMask.Width"), 5.0, 150.0, 0.5);
    obs_properties_add_float_slider(props, kHeightPct, obs_module_text("ShapeMask.Height"), 5.0, 150.0, 0.5);
    obs_properties_add_float_slider(props, kCornerPct, obs_module_text("ShapeMask.CornerRadius"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(props, kFeatherPx, obs_module_text("ShapeMask.Feather"), 0.0, 300.0, 0.5);
    obs_properties_add_bool(props, kInvert, obs_module_text("ShapeMask.Invert"));

    obs_properties_t *adj = obs_properties_create();
    obs_properties_add_float_slider(adj, kAdjBrightness, obs_module_text("ShapeMask.Adj.Brightness"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(adj, kAdjContrast, obs_module_text("ShapeMask.Adj.Contrast"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(adj, kAdjSaturation, obs_module_text("ShapeMask.Adj.Saturation"), -100.0, 100.0, 1.0);
    obs_properties_add_float_slider(adj, kAdjHue, obs_module_text("ShapeMask.Adj.Hue"), -180.0, 180.0, 1.0);
    obs_properties_add_color(adj, kAdjTintColor, obs_module_text("ShapeMask.Adj.TintColor"));
    obs_properties_add_float_slider(adj, kAdjTintStrength, obs_module_text("ShapeMask.Adj.TintStrength"), 0.0, 100.0, 1.0);
    obs_properties_add_group(props, "adjust_group", obs_module_text("ShapeMask.Adj.Group"),
                             OBS_GROUP_NORMAL, adj);

    obs_properties_t *dyn = obs_properties_create();
    obs_property_t *ds = obs_properties_add_list(dyn, kDynSource, obs_module_text("ShapeMask.Dyn.Source"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    add_video_source_entries(ds, true);
    obs_properties_add_path(dyn, kMaskImagePath, obs_module_text("ShapeMask.Image.Path"), OBS_PATH_FILE,
                            "Image Files (*.png *.jpg *.jpeg *.bmp *.tga *.gif *.webp);;All Files (*.*)",
                            nullptr);
    obs_property_t *dc = obs_properties_add_list(dyn, kDynChannel, obs_module_text("ShapeMask.Dyn.Channel"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(dc, obs_module_text("ShapeMask.Dyn.Alpha"), 0);
    obs_property_list_add_int(dc, obs_module_text("ShapeMask.Dyn.Luma"), 1);
    obs_property_list_add_int(dc, obs_module_text("ShapeMask.Dyn.Red"), 2);
    obs_property_list_add_int(dc, obs_module_text("ShapeMask.Dyn.Green"), 3);
    obs_property_list_add_int(dc, obs_module_text("ShapeMask.Dyn.Blue"), 4);
    obs_property_t *df = obs_properties_add_list(dyn, kDynFit, obs_module_text("ShapeMask.Dyn.Fit"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(df, obs_module_text("ShapeMask.Dyn.Stretch"), 0);
    obs_property_list_add_int(df, obs_module_text("ShapeMask.Dyn.Cover"), 1);
    obs_property_list_add_int(df, obs_module_text("ShapeMask.Dyn.Contain"), 2);
    obs_properties_add_float_slider(dyn, kDynThreshold, obs_module_text("ShapeMask.Dyn.Threshold"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(dyn, kDynContrast, obs_module_text("ShapeMask.Dyn.Contrast"), 0.1, 10.0, 0.1);
    obs_properties_add_float_slider(dyn, kDynFeather, obs_module_text("ShapeMask.Dyn.Feather"), 0.0, 32.0, 0.5);
    obs_properties_add_group(props, "dyn_group", obs_module_text("ShapeMask.Dyn.Group"),
                             OBS_GROUP_NORMAL, dyn);

    obs_property_t *showAdv = obs_properties_add_bool(props, kShowAdvanced,
                                                      obs_module_text("Common.ShowAdvanced"));
    obs_property_set_modified_callback(showAdv, on_vis_changed);

    obs_properties_t *adv = obs_properties_create();
    obs_properties_add_float_slider(adv, kCenterX, obs_module_text("ShapeMask.CenterX"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kCenterY, obs_module_text("ShapeMask.CenterY"), 0.0, 100.0, 0.5);
    obs_properties_add_bool(adv, kLockAspect, obs_module_text("ShapeMask.LockAspect"));
    obs_properties_add_float_slider(adv, kRotation, obs_module_text("ShapeMask.Rotation"), -180.0, 180.0, 0.5);
    obs_properties_add_float_slider(adv, kSquircleN, obs_module_text("ShapeMask.Squircle"), 2.0, 8.0, 0.1);
    obs_properties_add_int_slider(adv, kSides, obs_module_text("ShapeMask.Sides"), 3, 12, 1);
    obs_properties_add_float_slider(adv, kStarInner, obs_module_text("ShapeMask.StarInner"), 10.0, 95.0, 1.0);
    obs_properties_add_float_slider(adv, kWipeAngle, obs_module_text("ShapeMask.WipeAngle"), -180.0, 180.0, 1.0);
    obs_properties_add_float_slider(adv, kOpacity, obs_module_text("Common.Opacity"), 0.0, 100.0, 1.0);
    obs_property_t *pc = obs_properties_add_bool(adv, kPerCorner, obs_module_text("ShapeMask.PerCorner"));
    obs_property_set_modified_callback(pc, on_vis_changed);
    obs_properties_add_float_slider(adv, kCornerTL, obs_module_text("ShapeMask.CornerTL"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kCornerTR, obs_module_text("ShapeMask.CornerTR"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kCornerBR, obs_module_text("ShapeMask.CornerBR"), 0.0, 100.0, 0.5);
    obs_properties_add_float_slider(adv, kCornerBL, obs_module_text("ShapeMask.CornerBL"), 0.0, 100.0, 0.5);
    obs_properties_add_group(props, "advanced_group", obs_module_text("Common.AdvancedGroup"),
                             OBS_GROUP_NORMAL, adv);

    return props;
}

void sm_tick(void *data, float seconds)
{
    auto *f = static_cast<ShapeMaskFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    f->width.store(target ? obs_source_get_base_width(target) : 0, std::memory_order_relaxed);
    f->height.store(target ? obs_source_get_base_height(target) : 0, std::memory_order_relaxed);
    if (seconds > 0.0f) {
        const auto addNs = static_cast<uint64_t>(std::min(seconds, 1.0f) * 1.0e9f);
        f->pendingAnimNs.fetch_add(addNs, std::memory_order_relaxed);
    }
}

enum gs_color_space sm_get_color_space(void *data, size_t count,
                                       const enum gs_color_space *preferred)
{
    auto *f = static_cast<ShapeMaskFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void sm_render(void *data, gs_effect_t *)
{
    auto *f = static_cast<ShapeMaskFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t w = target ? obs_source_get_base_width(target) : 0;
    const uint32_t h = target ? obs_source_get_base_height(target) : 0;
    f->width.store(w, std::memory_order_relaxed);
    f->height.store(h, std::memory_order_relaxed);

    if (w == 0 || h == 0 || !f->effect) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    ShapeMaskSnapshot c;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        c = f->pending;
    }

    const enum gs_color_format fmt = pick_target_format(sm_get_color_space(f, 0, nullptr));
    gs_texture_t *dynTex = nullptr;
    uint32_t dynW = w;
    uint32_t dynH = h;
    if (c.shape == 6) {
        sync_image_on_gfx(f, false);
        if (!render_external_source_safe(f->source, c.dynSource, f->dynRender, w, h, fmt,
                                         &dynTex, &dynW, &dynH) ||
            !dynTex) {
            obs_source_skip_video_filter(f->source);
            return;
        }
    } else if (c.shape == 8) {
        destroy_target(f->dynRender);
        sync_image_on_gfx(f, true);
        if (!f->maskImgValid || !f->maskImg.texture) {
            obs_source_skip_video_filter(f->source);
            return;
        }
        dynTex = f->maskImg.texture;
        dynW = f->maskImg.cx;
        dynH = f->maskImg.cy;
    } else {
        destroy_target(f->dynRender);
        sync_image_on_gfx(f, false);
    }

    if (!capture_filter_input(f->source, f->input, w, h, fmt))
        return;
    gs_texture_t *srcTex = gs_texrender_get_texture(f->input);
    if (!srcTex)
        return;

    const float wf = static_cast<float>(w);
    const float hf = static_cast<float>(h);
    const float minDim = std::min(wf, hf);
    vec2 fs = {wf, hf};
    vec2 center = {c.centerX * wf, c.centerY * hf};
    vec2 half = c.lockAspect ? vec2{0.5f * c.widthPct * minDim, 0.5f * c.heightPct * minDim}
                             : vec2{0.5f * c.widthPct * wf, 0.5f * c.heightPct * hf};
    if (c.lockAspect) {
        const float r = 0.5f * std::min(c.widthPct, c.heightPct) * minDim;
        half = {r, r};
    }

    const float maxCorner = std::min(half.x, half.y);
    vec4 corners{};
    if (c.shape == 0 && c.perCorner) {
        corners = {c.cornerTL * 0.01f * maxCorner, c.cornerTR * 0.01f * maxCorner,
                   c.cornerBR * 0.01f * maxCorner, c.cornerBL * 0.01f * maxCorner};
    } else {
        const float cr = c.cornerPct * 0.01f * maxCorner;
        corners = {cr, cr, cr, cr};
    }

    constexpr float kDegToRad = 0.01745329251994329577f;
    vec2 dynSize = {static_cast<float>(dynW), static_cast<float>(dynH)};
    const float adjContrast = std::max(0.0f, 1.0f + c.adjContrast * 0.01f);
    const float adjSat = std::max(0.0f, 1.0f + c.adjSaturation * 0.01f);
    vec4 adjTint = obs_abgr_to_vec4_with_alpha(c.adjTintColor, c.adjTintStrength);

    gs_effect_set_texture(f->pInput, srcTex);
    gs_effect_set_texture(f->pMaskTex, dynTex ? dynTex : srcTex);
    gs_effect_set_int(f->pShape, c.shape);
    gs_effect_set_vec2(f->pFrameSize, &fs);
    gs_effect_set_vec2(f->pCenter, &center);
    gs_effect_set_vec2(f->pHalf, &half);
    gs_effect_set_float(f->pRot, c.rotationDeg * kDegToRad);
    gs_effect_set_vec4(f->pCorners, &corners);
    gs_effect_set_float(f->pSquircle, c.squircleN);
    gs_effect_set_int(f->pSides, c.sides);
    gs_effect_set_float(f->pStarInner, c.starInner);
    gs_effect_set_float(f->pFeather, c.featherPx);
    gs_effect_set_float(f->pWipeAngle, c.wipeAngleDeg * kDegToRad);
    gs_effect_set_int(f->pInvert, c.invert ? 1 : 0);
    gs_effect_set_float(f->pOpacity, c.opacity);
    gs_effect_set_int(f->pDynChannel, c.dynChannel);
    gs_effect_set_int(f->pDynFit, c.dynFit);
    gs_effect_set_vec2(f->pDynTexSize, &dynSize);
    gs_effect_set_float(f->pDynThreshold, c.dynThreshold);
    gs_effect_set_float(f->pDynContrast, c.dynContrast);
    gs_effect_set_float(f->pDynFeather, c.dynFeatherPx);
    gs_effect_set_int(f->pMaskAction, c.maskAction);
    gs_effect_set_float(f->pAdjBrightness, c.adjBrightness * 0.01f);
    gs_effect_set_float(f->pAdjContrast, adjContrast);
    gs_effect_set_float(f->pAdjSaturation, adjSat);
    gs_effect_set_float(f->pAdjHueRad, c.adjHueDeg * kDegToRad);
    gs_effect_set_vec4(f->pAdjTint, &adjTint);

    while (gs_effect_loop(f->effect, "Draw"))
        gs_draw_sprite(srcTex, 0, w, h);
}

} // namespace

void register_plexus_fx_shape_mask_filter()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("ShapeMask.Name"); };
    info.create = sm_create;
    info.destroy = sm_destroy;
    info.update = sm_update;
    info.get_defaults = sm_defaults;
    info.get_properties = sm_properties;
    info.video_tick = sm_tick;
    info.video_render = sm_render;
    info.video_get_color_space = sm_get_color_space;
    obs_register_source(&info);
}
