#include "SourceMirror.hpp"
#include "FxCommon.hpp"
#include "fx_ffi.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>
#include <unordered_set>

namespace {

using namespace plexus::fx;

constexpr const char *kSourceId = "plexus_fx_source_mirror";
constexpr const char *kCloneMode = "clone_mode";
constexpr const char *kTarget = "target_source";
constexpr const char *kPreset = "quick_preset";
constexpr const char *kFlipH = "flip_h";
constexpr const char *kFlipV = "flip_v";
constexpr const char *kReflection = "reflection_enabled";
constexpr const char *kMirrorAudio = "mirror_audio";
constexpr const char *kShowAdvanced = "show_advanced";

constexpr const char *kBufferMode = "buffer_mode";
constexpr const char *kActiveClone = "active_clone";
constexpr const char *kTopOpacity = "top_opacity";
constexpr const char *kFadeHeight = "fade_height";
constexpr const char *kFadeCurve = "fade_curve";
constexpr const char *kOpacity = "opacity";
constexpr const char *kTintColor = "tint_color";
constexpr const char *kTintStrength = "tint_strength";

// Guards nested once-per-tick buffered captures across mirrors.
thread_local int g_mirror_capture_depth = 0;
// Guards re-entrant obs_source_enum_active_tree walks from looping.
thread_local std::unordered_set<obs_source_t *> g_mirror_enum_guard;

struct EnumGuard {
    obs_source_t *src = nullptr;
    bool inserted = false;
    explicit EnumGuard(obs_source_t *s) : src(s)
    {
        if (src)
            inserted = g_mirror_enum_guard.insert(src).second;
    }
    ~EnumGuard()
    {
        if (inserted)
            g_mirror_enum_guard.erase(src);
    }
    EnumGuard(const EnumGuard &) = delete;
    EnumGuard &operator=(const EnumGuard &) = delete;
};

struct MirrorConfig {
    int cloneMode = 0;  // 0=Specific, 1=Current Program Scene, 2=Previous Program Scene
    int bufferMode = 0; // 0=Direct, 1=Full (1x), 2=Half (1/2), 3=Quarter (1/4)
    bool activeClone = false;
    std::string targetName;
    bool flipH = false;
    bool flipV = false;
    bool reflection = false;
    bool mirrorAudio = false;
    float topOpacity = 1.0f;
    float fadeHeight = 0.6f;
    float fadeCurve = 1.6f;
    float opacity = 1.0f;
    uint32_t tintColor = 0xFFFFFFFF;
    float tintStrength = 0.0f;
};

struct SourceMirror {
    obs_source_t *source = nullptr;

    // Strict leaf lock: NEVER call any libobs graph/channel/transition/source/release
    // function while holding `mutex` (only plain C++ fields and obs_weak_source_addref).
    std::mutex mutex;
    MirrorConfig cfg{};
    std::string lastProgramScene;
    std::string prevProgramScene;
    obs_weak_source_t *weakTarget = nullptr;
    bool hasFront = false;
    bool resetFrontPending = false;

    // Owned exclusively by mirror_tick (and cleaned up in mirror_destroy after ticking stops).
    obs_weak_source_t *tickWeak = nullptr;
    bool audioForwarded = false;
    bool showingForwarded = false;
    bool activeLeaseHeld = false;

    std::atomic<bool> isShowing{false};
    std::atomic<bool> targetInTreeCycle{false};
    std::atomic<int> bufferModeAtomic{0};
    std::atomic<bool> audioEnabled{false};
    std::atomic<uint32_t> width{0};
    std::atomic<uint32_t> height{0};
    std::atomic<bool> renderedThisTick{false};

    // Graphics-thread-only resources.
    gs_effect_t *effect = nullptr;
    gs_texrender_t *renderBuf = nullptr;
    gs_texrender_t *bufFront = nullptr;
    gs_texrender_t *bufBack = nullptr;

    gs_eparam_t *pInput = nullptr;
    gs_eparam_t *pFlipH = nullptr;
    gs_eparam_t *pFlipV = nullptr;
    gs_eparam_t *pReflect = nullptr;
    gs_eparam_t *pTopOp = nullptr;
    gs_eparam_t *pFadeH = nullptr;
    gs_eparam_t *pFadeCurve = nullptr;
    gs_eparam_t *pOpacity = nullptr;
    gs_eparam_t *pTint = nullptr;
};

std::string query_program_scene_name()
{
    obs_source_t *out = obs_get_output_source(0);
    if (!out)
        return {};

    obs_source_t *inner = nullptr;
    obs_source_t *scene = out;
    if (obs_source_get_type(out) == OBS_SOURCE_TYPE_TRANSITION) {
        inner = obs_transition_get_active_source(out);
        if (!inner)
            inner = obs_transition_get_source(out, OBS_TRANSITION_SOURCE_A);
        if (inner)
            scene = inner;
    }

    std::string name;
    if (scene && obs_source_get_type(scene) == OBS_SOURCE_TYPE_SCENE) {
        const char *n = obs_source_get_name(scene);
        if (n && *n)
            name = n;
    }

    if (inner)
        obs_source_release(inner);
    obs_source_release(out);
    return name;
}

std::string desired_target_name_locked(const SourceMirror *m)
{
    if (m->cfg.cloneMode == 1)
        return m->lastProgramScene;
    if (m->cfg.cloneMode == 2)
        return m->prevProgramScene;
    return m->cfg.targetName;
}

void mirror_audio_cb(void *param, obs_source_t *, const struct audio_data *ad, bool muted)
{
    auto *m = static_cast<SourceMirror *>(param);
    if (!m || muted || !ad || ad->frames == 0 || !m->audioEnabled.load(std::memory_order_relaxed))
        return;

    audio_t *audio = obs_get_audio();
    const struct audio_output_info *aoi = audio ? audio_output_get_info(audio) : nullptr;
    if (!aoi)
        return;

    struct obs_source_audio osa{};
    for (size_t i = 0; i < MAX_AV_PLANES; ++i)
        osa.data[i] = ad->data[i];
    osa.frames = ad->frames;
    osa.speakers = aoi->speakers;
    osa.format = aoi->format;
    osa.samples_per_sec = aoi->samples_per_sec;
    osa.timestamp = ad->timestamp;
    obs_source_output_audio(m->source, &osa);
}

// Unlocked helper: releases any forwarded state/callback on a live addref'd source.
void release_forwards_on_source(SourceMirror *m, obs_source_t *t)
{
    if (t) {
        if (m->audioForwarded)
            obs_source_remove_audio_capture_callback(t, mirror_audio_cb, m);
        if (m->showingForwarded)
            obs_source_dec_showing(t);
        if (m->activeLeaseHeld)
            obs_source_dec_active(t);
    }
    m->audioForwarded = false;
    m->showingForwarded = false;
    m->activeLeaseHeld = false;
}

// Unlocked helper: tears down tickWeak and all forwarded state on its target.
void detach_tick_target(SourceMirror *m)
{
    if (m->tickWeak) {
        obs_source_t *t = obs_weak_source_get_source(m->tickWeak);
        release_forwards_on_source(m, t);
        if (t)
            obs_source_release(t);
        obs_weak_source_release(m->tickWeak);
        m->tickWeak = nullptr;
    } else {
        m->audioForwarded = false;
        m->showingForwarded = false;
        m->activeLeaseHeld = false;
    }
}

// Publishes a weak target reference for render/enum under leaf lock; releases old ref unlocked.
void publish_render_weak(SourceMirror *m, obs_weak_source_t *newWeak)
{
    if (newWeak)
        obs_weak_source_addref(newWeak);

    obs_weak_source_t *old = nullptr;
    {
        std::lock_guard<std::mutex> lk(m->mutex);
        if (m->weakTarget == newWeak) {
            // Identical pointer: release the redundant addref we just took outside the lock.
            old = newWeak;
        } else {
            old = m->weakTarget;
            m->weakTarget = newWeak;
        }
    }
    if (old)
        obs_weak_source_release(old);
}

void mirror_update(void *data, obs_data_t *s)
{
    auto *m = static_cast<SourceMirror *>(data);
    MirrorConfig c;
    c.cloneMode = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kCloneMode), 0, 2));
    c.bufferMode = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kBufferMode), 0, 3));
    c.activeClone = obs_data_get_bool(s, kActiveClone);
    const char *tn = obs_data_get_string(s, kTarget);
    c.targetName = tn ? tn : "";
    c.flipH = obs_data_get_bool(s, kFlipH);
    c.flipV = obs_data_get_bool(s, kFlipV);
    c.reflection = obs_data_get_bool(s, kReflection);
    c.mirrorAudio = obs_data_get_bool(s, kMirrorAudio);
    c.topOpacity = std::clamp(static_cast<float>(obs_data_get_double(s, kTopOpacity)) * 0.01f, 0.0f, 1.0f);
    c.fadeHeight = std::clamp(static_cast<float>(obs_data_get_double(s, kFadeHeight)) * 0.01f, 0.05f, 1.0f);
    c.fadeCurve = std::clamp(static_cast<float>(obs_data_get_double(s, kFadeCurve)), 0.25f, 4.0f);
    c.opacity = std::clamp(static_cast<float>(obs_data_get_double(s, kOpacity)) * 0.01f, 0.0f, 1.0f);
    c.tintColor = static_cast<uint32_t>(obs_data_get_int(s, kTintColor));
    c.tintStrength = std::clamp(static_cast<float>(obs_data_get_double(s, kTintStrength)) * 0.01f, 0.0f, 1.0f);

    m->audioEnabled.store(c.mirrorAudio, std::memory_order_relaxed);
    m->bufferModeAtomic.store(c.bufferMode, std::memory_order_relaxed);
    m->renderedThisTick.store(false, std::memory_order_relaxed);

    obs_weak_source_t *oldWeak = nullptr;
    bool modeOrTargetChanged = false;
    {
        std::lock_guard<std::mutex> lk(m->mutex);
        modeOrTargetChanged =
            (c.cloneMode != m->cfg.cloneMode) || (c.targetName != m->cfg.targetName);
        m->cfg = std::move(c);
        if (modeOrTargetChanged) {
            oldWeak = m->weakTarget;
            m->weakTarget = nullptr;
            m->resetFrontPending = true;
        }
    }
    if (modeOrTargetChanged) {
        m->width.store(0, std::memory_order_relaxed);
        m->height.store(0, std::memory_order_relaxed);
    }
    if (oldWeak)
        obs_weak_source_release(oldWeak);
}

void *mirror_create(obs_data_t *s, obs_source_t *source)
{
    auto *m = new SourceMirror();
    m->source = source;
    obs_enter_graphics();
    m->effect = load_effect_checked("shaders/mirror.effect");
    if (m->effect) {
        auto *e = m->effect;
        m->pInput = gs_effect_get_param_by_name(e, "fx_input");
        m->pFlipH = gs_effect_get_param_by_name(e, "flip_h");
        m->pFlipV = gs_effect_get_param_by_name(e, "flip_v");
        m->pReflect = gs_effect_get_param_by_name(e, "reflection_enabled");
        m->pTopOp = gs_effect_get_param_by_name(e, "top_opacity");
        m->pFadeH = gs_effect_get_param_by_name(e, "fade_height");
        m->pFadeCurve = gs_effect_get_param_by_name(e, "fade_curve");
        m->pOpacity = gs_effect_get_param_by_name(e, "opacity");
        m->pTint = gs_effect_get_param_by_name(e, "tint_color");
    }
    obs_leave_graphics();
    mirror_update(m, s);
    return m;
}

void mirror_destroy(void *data)
{
    auto *m = static_cast<SourceMirror *>(data);
    publish_render_weak(m, nullptr);
    detach_tick_target(m);
    obs_enter_graphics();
    gs_effect_destroy(m->effect);
    destroy_target(m->renderBuf);
    destroy_target(m->bufFront);
    destroy_target(m->bufBack);
    obs_leave_graphics();
    delete m;
}

void mirror_defaults(obs_data_t *s)
{
    obs_data_set_default_int(s, kCloneMode, 0);
    obs_data_set_default_int(s, kBufferMode, 0);
    obs_data_set_default_bool(s, kActiveClone, false);
    obs_data_set_default_int(s, kPreset, 0);
    obs_data_set_default_bool(s, kFlipH, false);
    obs_data_set_default_bool(s, kFlipV, false);
    obs_data_set_default_bool(s, kReflection, false);
    obs_data_set_default_bool(s, kMirrorAudio, false);
    obs_data_set_default_double(s, kTopOpacity, 48.0);
    obs_data_set_default_double(s, kFadeHeight, 55.0);
    obs_data_set_default_double(s, kFadeCurve, 1.8);
    obs_data_set_default_double(s, kOpacity, 100.0);
    obs_data_set_default_int(s, kTintColor, argb_to_obs_abgr(0xFF3CA0FF));
    obs_data_set_default_double(s, kTintStrength, 0.0);
    obs_data_set_default_bool(s, kShowAdvanced, false);
}

void update_visibility(obs_properties_t *props, obs_data_t *s)
{
    const int64_t mode = obs_data_get_int(s, kCloneMode);
    if (obs_property_t *p = obs_properties_get(props, kTarget))
        obs_property_set_visible(p, mode == 0);
    if (obs_property_t *p = obs_properties_get(props, "advanced_group"))
        obs_property_set_visible(p, obs_data_get_bool(s, kShowAdvanced));
}

bool on_preset_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    const uint32_t id = static_cast<uint32_t>(obs_data_get_int(s, kPreset));
    if (id == 0)
        return false;
    FxMirrorPreset p{};
    if (!fx_mirror_get_preset(id, &p))
        return false;
    obs_data_set_int(s, kCloneMode, p.clone_mode);
    obs_data_set_int(s, kBufferMode, p.buffer_mode);
    obs_data_set_bool(s, kFlipH, p.flip_h);
    obs_data_set_bool(s, kFlipV, p.flip_v);
    obs_data_set_bool(s, kReflection, p.reflection_enabled);
    obs_data_set_double(s, kTopOpacity, p.top_opacity);
    obs_data_set_double(s, kFadeHeight, p.fade_height);
    obs_data_set_double(s, kFadeCurve, p.fade_curve);
    obs_data_set_double(s, kOpacity, p.opacity);
    update_visibility(props, s);
    return true;
}

bool on_vis_changed(obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    update_visibility(props, s);
    return true;
}

obs_properties_t *mirror_properties(void *)
{
    obs_properties_t *props = obs_properties_create();

    obs_property_t *cm = obs_properties_add_list(props, kCloneMode, obs_module_text("Mirror.CloneMode"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(cm, obs_module_text("Mirror.CloneMode.Specific"), 0);
    obs_property_list_add_int(cm, obs_module_text("Mirror.CloneMode.CurrentScene"), 1);
    obs_property_list_add_int(cm, obs_module_text("Mirror.CloneMode.PreviousScene"), 2);
    obs_property_set_modified_callback(cm, on_vis_changed);

    obs_property_t *ts = obs_properties_add_list(props, kTarget, obs_module_text("Mirror.Target"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    add_video_source_entries(ts, true);

    obs_property_t *preset = obs_properties_add_list(props, kPreset, obs_module_text("Common.Preset"),
                                                     OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(preset, obs_module_text("Common.Preset.Custom"), 0);
    obs_property_list_add_int(preset, obs_module_text("Mirror.Preset.Clean"), 1);
    obs_property_list_add_int(preset, obs_module_text("Mirror.Preset.SoftReflect"), 2);
    obs_property_list_add_int(preset, obs_module_text("Mirror.Preset.GlossyReflect"), 3);
    obs_property_list_add_int(preset, obs_module_text("Mirror.Preset.FlipH"), 4);
    obs_property_list_add_int(preset, obs_module_text("Mirror.Preset.LiveBackdrop"), 5);
    obs_property_set_modified_callback(preset, on_preset_changed);

    obs_properties_add_bool(props, kFlipH, obs_module_text("Mirror.FlipH"));
    obs_properties_add_bool(props, kFlipV, obs_module_text("Mirror.FlipV"));
    obs_properties_add_bool(props, kReflection, obs_module_text("Mirror.Reflection"));
    obs_properties_add_bool(props, kMirrorAudio, obs_module_text("Mirror.MirrorAudio"));

    obs_property_t *showAdv = obs_properties_add_bool(props, kShowAdvanced,
                                                      obs_module_text("Common.ShowAdvanced"));
    obs_property_set_modified_callback(showAdv, on_vis_changed);

    obs_properties_t *adv = obs_properties_create();
    obs_property_t *bm = obs_properties_add_list(adv, kBufferMode, obs_module_text("Mirror.BufferMode"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(bm, obs_module_text("Mirror.Buffer.Direct"), 0);
    obs_property_list_add_int(bm, obs_module_text("Mirror.Buffer.Full"), 1);
    obs_property_list_add_int(bm, obs_module_text("Mirror.Buffer.Half"), 2);
    obs_property_list_add_int(bm, obs_module_text("Mirror.Buffer.Quarter"), 3);
    obs_properties_add_bool(adv, kActiveClone, obs_module_text("Mirror.ActiveClone"));

    obs_properties_add_float_slider(adv, kTopOpacity, obs_module_text("Mirror.TopOpacity"), 0.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kFadeHeight, obs_module_text("Mirror.FadeHeight"), 5.0, 100.0, 1.0);
    obs_properties_add_float_slider(adv, kFadeCurve, obs_module_text("Mirror.FadeCurve"), 0.25, 4.0, 0.05);
    obs_properties_add_float_slider(adv, kOpacity, obs_module_text("Common.Opacity"), 0.0, 100.0, 1.0);
    obs_properties_add_color(adv, kTintColor, obs_module_text("Mirror.TintColor"));
    obs_properties_add_float_slider(adv, kTintStrength, obs_module_text("Mirror.TintStrength"), 0.0, 100.0, 1.0);
    obs_properties_add_group(props, "advanced_group", obs_module_text("Common.AdvancedGroup"),
                             OBS_GROUP_NORMAL, adv);
    return props;
}

// Zero-lock, zero-libobs callbacks: never re-enter transition/channel SRWLOCKs on show/hide.
void mirror_show(void *data)
{
    static_cast<SourceMirror *>(data)->isShowing.store(true, std::memory_order_release);
}

void mirror_hide(void *data)
{
    static_cast<SourceMirror *>(data)->isShowing.store(false, std::memory_order_release);
}

void mirror_enum_active(void *data, obs_source_enum_proc_t cb, void *param)
{
    auto *m = static_cast<SourceMirror *>(data);
    if (g_mirror_enum_guard.count(m->source) > 0)
        return;
    if (m->targetInTreeCycle.load(std::memory_order_relaxed))
        return;
    // Buffered mode breaks synchronous tree dependency so self-scene mirrors
    // can be added to their own scene safely (active lease handles keep-alive).
    if (m->bufferModeAtomic.load(std::memory_order_relaxed) > 0)
        return;

    obs_weak_source_t *weak = nullptr;
    {
        if (!m->mutex.try_lock())
            return;
        weak = m->weakTarget;
        if (weak)
            obs_weak_source_addref(weak);
        m->mutex.unlock();
    }
    if (!weak)
        return;

    obs_source_t *t = obs_weak_source_get_source(weak);
    obs_weak_source_release(weak);
    if (t) {
        if (t != m->source && !obs_source_removed(t)) {
            EnumGuard guard(m->source);
            cb(m->source, t, param);
        }
        obs_source_release(t);
    }
}

// Sole owner of target resolution, program-scene polling, cycle checks, and lease forwarding.
void mirror_tick(void *data, float)
{
    auto *m = static_cast<SourceMirror *>(data);
    m->renderedThisTick.store(false, std::memory_order_relaxed);

    const std::string curProg = query_program_scene_name();
    const bool srcShowing = m->isShowing.load(std::memory_order_acquire) || obs_source_showing(m->source);

    MirrorConfig c;
    std::string want;
    {
        std::lock_guard<std::mutex> lk(m->mutex);
        if (!curProg.empty() && curProg != m->lastProgramScene) {
            if (!m->lastProgramScene.empty())
                m->prevProgramScene = m->lastProgramScene;
            m->lastProgramScene = curProg;
        }
        c = m->cfg;
        want = desired_target_name_locked(m);
    }

    if (want.empty()) {
        detach_tick_target(m);
        publish_render_weak(m, nullptr);
        m->targetInTreeCycle.store(false, std::memory_order_relaxed);
        m->width.store(0, std::memory_order_relaxed);
        m->height.store(0, std::memory_order_relaxed);
        return;
    }

    obs_source_t *cur = m->tickWeak ? obs_weak_source_get_source(m->tickWeak) : nullptr;
    if (cur) {
        const char *curName = obs_source_get_name(cur);
        if (obs_source_removed(cur) || !curName || want != curName) {
            obs_source_release(cur);
            cur = nullptr;
            detach_tick_target(m);
        }
    } else if (m->tickWeak) {
        detach_tick_target(m);
    }

    if (!cur) {
        obs_source_t *found = obs_get_source_by_name(want.c_str());
        if (!found || found == m->source || obs_source_removed(found)) {
            m->targetInTreeCycle.store(found == m->source, std::memory_order_relaxed);
            if (found)
                obs_source_release(found);
            detach_tick_target(m);
            publish_render_weak(m, nullptr);
            m->width.store(0, std::memory_order_relaxed);
            m->height.store(0, std::memory_order_relaxed);
            return;
        }
        m->tickWeak = obs_source_get_weak_source(found);
        cur = found;
    }

    bool inTree = (cur == m->source);
    if (!inTree) {
        EnumGuard guard(m->source);
        inTree = source_tree_contains(cur, m->source);
    }
    m->targetInTreeCycle.store(inTree, std::memory_order_relaxed);

    if (inTree && c.bufferMode == 0) {
        release_forwards_on_source(m, cur);
        obs_source_release(cur);
        detach_tick_target(m);
        publish_render_weak(m, nullptr);
        m->width.store(0, std::memory_order_relaxed);
        m->height.store(0, std::memory_order_relaxed);
        return;
    }

    if (inTree && c.bufferMode > 0) {
        release_forwards_on_source(m, cur);
        publish_render_weak(m, m->tickWeak);
        m->width.store(obs_source_get_width(cur), std::memory_order_relaxed);
        m->height.store(obs_source_get_height(cur), std::memory_order_relaxed);
        obs_source_release(cur);
        return;
    }

    // Non-cyclic target: reconcile showing, active lease, and audio capture on `cur`.
    if (srcShowing && !m->showingForwarded) {
        obs_source_inc_showing(cur);
        m->showingForwarded = true;
    } else if (!srcShowing && m->showingForwarded) {
        obs_source_dec_showing(cur);
        m->showingForwarded = false;
    }

    if (c.activeClone && !m->activeLeaseHeld) {
        obs_source_inc_active(cur);
        m->activeLeaseHeld = true;
    } else if (!c.activeClone && m->activeLeaseHeld) {
        obs_source_dec_active(cur);
        m->activeLeaseHeld = false;
    }

    if (c.mirrorAudio && !m->audioForwarded) {
        obs_source_add_audio_capture_callback(cur, mirror_audio_cb, m);
        m->audioForwarded = true;
    } else if (!c.mirrorAudio && m->audioForwarded) {
        obs_source_remove_audio_capture_callback(cur, mirror_audio_cb, m);
        m->audioForwarded = false;
    }

    publish_render_weak(m, m->tickWeak);
    m->width.store(obs_source_get_width(cur), std::memory_order_relaxed);
    m->height.store(obs_source_get_height(cur), std::memory_order_relaxed);
    obs_source_release(cur);
}

uint32_t mirror_get_width(void *data)
{
    return static_cast<SourceMirror *>(data)->width.load(std::memory_order_relaxed);
}

uint32_t mirror_get_height(void *data)
{
    return static_cast<SourceMirror *>(data)->height.load(std::memory_order_relaxed);
}

void draw_texture_with_mirror(SourceMirror *m, const MirrorConfig &c, gs_texture_t *tex,
                              uint32_t w, uint32_t h)
{
    if (!tex || w == 0 || h == 0)
        return;

    const bool passthrough = !c.flipH && !c.flipV && !c.reflection && c.opacity >= 0.999f &&
                             c.tintStrength <= 0.001f;
    if (passthrough || !m->effect) {
        gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
        gs_eparam_t *img = gs_effect_get_param_by_name(def, "image");
        gs_effect_set_texture(img, tex);
        while (gs_effect_loop(def, "Draw"))
            gs_draw_sprite(tex, 0, w, h);
        return;
    }

    vec4 tint = obs_abgr_to_vec4_with_alpha(c.tintColor, c.tintStrength);
    gs_effect_set_texture(m->pInput, tex);
    gs_effect_set_int(m->pFlipH, c.flipH ? 1 : 0);
    gs_effect_set_int(m->pFlipV, c.flipV ? 1 : 0);
    gs_effect_set_int(m->pReflect, c.reflection ? 1 : 0);
    gs_effect_set_float(m->pTopOp, c.topOpacity);
    gs_effect_set_float(m->pFadeH, c.fadeHeight);
    gs_effect_set_float(m->pFadeCurve, c.fadeCurve);
    gs_effect_set_float(m->pOpacity, c.opacity);
    gs_effect_set_vec4(m->pTint, &tint);

    while (gs_effect_loop(m->effect, "Draw"))
        gs_draw_sprite(tex, 0, w, h);
}

// Pure render-only: zero graph mutation, zero channel/transition queries.
void mirror_render(void *data, gs_effect_t *)
{
    auto *m = static_cast<SourceMirror *>(data);

    // Re-entry guard: in buffered mode, return the previous completed frame safely.
    if (active_render_contains(m->source)) {
        MirrorConfig c;
        bool canDraw = false;
        {
            std::lock_guard<std::mutex> lk(m->mutex);
            c = m->cfg;
            canDraw = (c.bufferMode > 0 && m->hasFront && !m->resetFrontPending &&
                       m->bufFront != nullptr);
        }
        if (canDraw) {
            const uint32_t w = m->width.load(std::memory_order_relaxed);
            const uint32_t h = m->height.load(std::memory_order_relaxed);
            draw_texture_with_mirror(m, c, gs_texrender_get_texture(m->bufFront), w, h);
        }
        return;
    }

    MirrorConfig c;
    obs_weak_source_t *weak = nullptr;
    {
        std::lock_guard<std::mutex> lk(m->mutex);
        c = m->cfg;
        if (m->resetFrontPending) {
            m->hasFront = false;
            m->resetFrontPending = false;
        }
        weak = m->weakTarget;
        if (weak)
            obs_weak_source_addref(weak);
    }

    obs_source_t *t = nullptr;
    if (weak) {
        t = obs_weak_source_get_source(weak);
        obs_weak_source_release(weak);
    }

    const bool inTree = m->targetInTreeCycle.load(std::memory_order_relaxed);
    if (!t || t == m->source || obs_source_removed(t) || (inTree && c.bufferMode == 0)) {
        if (t)
            obs_source_release(t);
        return;
    }

    const uint32_t w = obs_source_get_width(t);
    const uint32_t h = obs_source_get_height(t);
    m->width.store(w, std::memory_order_relaxed);
    m->height.store(h, std::memory_order_relaxed);
    if (w == 0 || h == 0) {
        obs_source_release(t);
        return;
    }

    const enum gs_color_format fmt =
        pick_target_format(obs_source_get_color_space(t, 0, nullptr));

    // ---- Buffered once-per-tick double-buffered path (Full / Half / Quarter) ----
    if (c.bufferMode > 0) {
        const uint32_t div = (c.bufferMode == 2) ? 2u : (c.bufferMode == 3) ? 4u : 1u;
        const uint32_t bw = std::max(1u, w / div);
        const uint32_t bh = std::max(1u, h / div);

        if (!m->renderedThisTick.load(std::memory_order_relaxed) && g_mirror_capture_depth < 2) {
            gs_texrender_t *back = ensure_target(m->bufBack, fmt);
            if (back) {
                gs_texrender_reset(back);
                if (gs_texrender_begin(back, bw, bh)) {
                    ++g_mirror_capture_depth;
                    {
                        ActiveRenderGuard selfGuard(m->source);
                        const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
                        gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
                        gs_blend_state_push();
                        gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
                        gs_ortho(0.0f, static_cast<float>(bw), 0.0f, static_cast<float>(bh),
                                 -100.0f, 100.0f);
                        gs_matrix_push();
                        gs_matrix_scale3f(static_cast<float>(bw) / static_cast<float>(w),
                                          static_cast<float>(bh) / static_cast<float>(h), 1.0f);
                        if (!inTree) {
                            ActiveRenderGuard tgtGuard(t);
                            obs_source_video_render(t);
                        } else {
                            obs_source_video_render(t);
                        }
                        gs_matrix_pop();
                        gs_blend_state_pop();
                    }
                    --g_mirror_capture_depth;
                    gs_texrender_end(back);
                    std::swap(m->bufFront, m->bufBack);
                    {
                        std::lock_guard<std::mutex> lk(m->mutex);
                        m->hasFront = true;
                    }
                    m->renderedThisTick.store(true, std::memory_order_relaxed);
                }
            }
        }
        obs_source_release(t);

        bool canDraw = false;
        {
            std::lock_guard<std::mutex> lk(m->mutex);
            canDraw = (m->hasFront && !m->resetFrontPending && m->bufFront != nullptr);
        }
        if (canDraw)
            draw_texture_with_mirror(m, c, gs_texrender_get_texture(m->bufFront), w, h);
        return;
    }

    // ---- Direct zero-copy path ----
    ActiveRenderGuard selfGuard(m->source);
    const bool passthrough = !c.flipH && !c.flipV && !c.reflection && c.opacity >= 0.999f &&
                             c.tintStrength <= 0.001f;
    if (passthrough || !m->effect) {
        ActiveRenderGuard tgtGuard(t);
        obs_source_video_render(t);
        obs_source_release(t);
        return;
    }

    gs_texrender_t *buf = ensure_target(m->renderBuf, fmt);
    if (!buf) {
        obs_source_release(t);
        return;
    }
    gs_texrender_reset(buf);
    if (!gs_texrender_begin(buf, w, h)) {
        obs_source_release(t);
        return;
    }
    {
        ActiveRenderGuard tgtGuard(t);
        const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
        gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
        gs_blend_state_push();
        gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
        gs_ortho(0.0f, static_cast<float>(w), 0.0f, static_cast<float>(h), -100.0f, 100.0f);
        obs_source_video_render(t);
        gs_blend_state_pop();
    }
    gs_texrender_end(buf);
    obs_source_release(t);

    draw_texture_with_mirror(m, c, gs_texrender_get_texture(buf), w, h);
}

} // namespace

void register_plexus_fx_source_mirror()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_INPUT;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_AUDIO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("Mirror.Name"); };
    info.create = mirror_create;
    info.destroy = mirror_destroy;
    info.update = mirror_update;
    info.get_defaults = mirror_defaults;
    info.get_properties = mirror_properties;
    info.show = mirror_show;
    info.hide = mirror_hide;
    info.enum_active_sources = mirror_enum_active;
    info.video_tick = mirror_tick;
    info.video_render = mirror_render;
    info.get_width = mirror_get_width;
    info.get_height = mirror_get_height;
    obs_register_source(&info);
}
