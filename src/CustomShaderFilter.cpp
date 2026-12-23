#include "CustomShaderFilter.hpp"
#include "FxCommon.hpp"
#include "fx_ffi.h"

#include <util/bmem.h>
#include <util/platform.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace {

using namespace plexus::fx;

constexpr const char *kSourceId = "plexus_fx_shader_filter";
constexpr const char *kShaderMode = "shader_mode";   // 0=Builtin, 1=Inline, 2=File
constexpr const char *kBuiltinId = "builtin_id";
constexpr const char *kShaderPath = "shader_path";
constexpr const char *kShaderCode = "shader_code";
constexpr const char *kAudioSource = "audio_source";
constexpr const char *kAudioGain = "audio_gain";
constexpr const char *kMix = "mix";
constexpr const char *kCompileStatus = "compile_status";
constexpr const char *kParamsGroup = "shader_params_group";

struct CachedParam {
    std::string name;
    std::string label;
    std::string propKey; // "up_<name>"
    int32_t kind = FX_SHADER_PARAM_FLOAT;
    float minVal = 0.0f;
    float maxVal = 1.0f;
    float stepVal = 0.01f;
    float defaultVal[4]{};
};

struct ParamValue {
    std::string name;
    int32_t kind = FX_SHADER_PARAM_FLOAT;
    float f = 0.0f;
    int32_t i = 0;
    bool b = false;
    vec4 color = {1.0f, 1.0f, 1.0f, 1.0f};
};

struct ShaderSnapshot {
    int mode = 0;
    int builtinId = 0;
    std::string filePath;
    std::string inlineCode;
    std::string audioSourceName;
    float audioGain = 1.0f;
    float mix = 1.0f;
    std::vector<ParamValue> paramValues;
};

struct PreparedCache {
    uint64_t generation = 0;
    std::string virtualName;
    std::string hlsl;
    std::vector<CachedParam> params;
    bool isFullEffect = false;
};

std::string read_text_file_utf8(const std::string &path)
{
    if (path.empty())
        return {};
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open())
        return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

int64_t query_file_mtime(const std::string &path)
{
    if (path.empty())
        return 0;
    struct stat st{};
    if (os_stat(path.c_str(), &st) != 0)
        return 0;
    return static_cast<int64_t>(st.st_mtime);
}

std::string get_active_raw_source(int mode, int builtinId, const std::string &filePath,
                                  const std::string &inlineCode, std::string &outVirtualName)
{
    if (mode == 0) {
        const uint32_t count = fx_custom_shader_builtin_count();
        const uint32_t idx = count > 0 ? static_cast<uint32_t>(std::clamp(builtinId, 0, static_cast<int>(count - 1))) : 0;
        const char *name = fx_custom_shader_builtin_name(idx);
        const char *src = fx_custom_shader_builtin_source(idx);
        outVirtualName = name ? std::string("builtin:") + name : "builtin:shader";
        return src ? src : "";
    }
    if (mode == 2) {
        outVirtualName = filePath.empty() ? "file:empty" : filePath;
        return read_text_file_utf8(filePath);
    }
    outVirtualName = "inline:custom.shader";
    return inlineCode;
}

std::vector<CachedParam> parse_params_from_raw(const std::string &raw, std::string *outHlsl = nullptr,
                                               bool *outFullEffect = nullptr)
{
    std::vector<CachedParam> list;
    if (raw.empty())
        return list;
    FxPreparedShader *prep = fx_shader_prepare(raw.c_str());
    if (!prep)
        return list;
    if (outHlsl) {
        const char *h = fx_shader_hlsl_ptr(prep);
        *outHlsl = h ? h : "";
    }
    if (outFullEffect)
        *outFullEffect = fx_shader_is_full_effect(prep);
    const uint32_t n = fx_shader_param_count(prep);
    list.reserve(n);
    for (uint32_t i = 0; i < n; ++i) {
        FxShaderParam fp{};
        if (fx_shader_get_param(prep, i, &fp)) {
            CachedParam cp;
            cp.name = fp.name;
            cp.label = fp.label;
            cp.propKey = "up_" + cp.name;
            cp.kind = fp.kind;
            cp.minVal = fp.min_val;
            cp.maxVal = fp.max_val;
            cp.stepVal = fp.step_val;
            std::memcpy(cp.defaultVal, fp.default_val, sizeof(cp.defaultVal));
            list.push_back(std::move(cp));
        }
    }
    fx_shader_free(prep);
    return list;
}

uint32_t rgba_floats_to_obs_abgr(const float c[4])
{
    auto ch = [](float v) -> uint32_t {
        return static_cast<uint32_t>(std::clamp(std::lround(v * 255.0f), 0L, 255L));
    };
    return (ch(c[3]) << 24) | (ch(c[2]) << 16) | (ch(c[1]) << 8) | ch(c[0]);
}

void obs_color_alpha_to_vec4(uint32_t abgr, vec4 &out)
{
    out.x = static_cast<float>(abgr & 0xFFu) / 255.0f;
    out.y = static_cast<float>((abgr >> 8) & 0xFFu) / 255.0f;
    out.z = static_cast<float>((abgr >> 16) & 0xFFu) / 255.0f;
    out.w = static_cast<float>((abgr >> 24) & 0xFFu) / 255.0f;
}

struct CustomShaderFilter {
    obs_source_t *source = nullptr;

    // Strict leaf lock: NEVER call libobs graph/source/release functions while locked.
    std::mutex configMutex;
    ShaderSnapshot pending{};
    PreparedCache prepared{};
    std::string lastRawSource;
    std::string lastCompileError;
    bool compileSucceeded = false;
    bool forceReloadPending = false;
    uint64_t generationCounter = 0;

    // Owned exclusively by cs_tick (and torn down unlocked in cs_destroy).
    obs_weak_source_t *audioTickWeak = nullptr;
    bool audioAttached = false;
    std::string audioAttachedName;
    float filePollAccum = 0.0f;
    int64_t lastFileMtime = 0;
    std::string watchedFilePath;

    // Lock-free audio metering updated on audio thread, smoothed in cs_tick.
    std::atomic<float> blockRms{0.0f};
    std::atomic<float> blockPeak{0.0f};
    std::atomic<float> smoothRms{0.0f};
    std::atomic<float> smoothPeak{0.0f};
    std::atomic<float> elapsedSec{0.0f};
    std::atomic<uint32_t> width{0};
    std::atomic<uint32_t> height{0};
    std::atomic<uint32_t> randSeed{1u};

    // Graphics-thread-only state
    gs_effect_t *customFx = nullptr;
    uint64_t loadedGen = 0;
    gs_texrender_t *input = nullptr;
    std::vector<CachedParam> gfxParams;
    std::vector<gs_eparam_t *> pUserParams;
    gs_eparam_t *pImage = nullptr;
    gs_eparam_t *pElapsed = nullptr;
    gs_eparam_t *pLocalTime = nullptr;
    gs_eparam_t *pUvSize = nullptr;
    gs_eparam_t *pUvPixel = nullptr;
    gs_eparam_t *pUvOffset = nullptr;
    gs_eparam_t *pUvScale = nullptr;
    gs_eparam_t *pRandF = nullptr;
    gs_eparam_t *pLoops = nullptr;
    gs_eparam_t *pAudioRms = nullptr;
    gs_eparam_t *pAudioPeak = nullptr;
    gs_eparam_t *pMix = nullptr;
};

// Lock-free, allocation-free audio capture callback.
void cs_audio_cb(void *param, obs_source_t *, const struct audio_data *ad, bool muted)
{
    auto *f = static_cast<CustomShaderFilter *>(param);
    if (!f || muted || !ad || ad->frames == 0) {
        if (f) {
            f->blockRms.store(0.0f, std::memory_order_relaxed);
            f->blockPeak.store(0.0f, std::memory_order_relaxed);
        }
        return;
    }

    double sumSq = 0.0;
    float peak = 0.0f;
    size_t count = 0;
    for (size_t ch = 0; ch < MAX_AV_PLANES; ++ch) {
        if (!ad->data[ch])
            continue;
        const auto *samples = reinterpret_cast<const float *>(ad->data[ch]);
        for (uint32_t i = 0; i < ad->frames; ++i) {
            const float s = samples[i];
            if (!std::isfinite(s))
                continue;
            const float a = std::fabs(s);
            if (a > peak)
                peak = a;
            sumSq += static_cast<double>(s) * static_cast<double>(s);
            ++count;
        }
    }
    const float rms = (count > 0) ? static_cast<float>(std::sqrt(sumSq / static_cast<double>(count))) : 0.0f;
    f->blockRms.store(std::clamp(rms, 0.0f, 1.0f), std::memory_order_relaxed);
    f->blockPeak.store(std::clamp(peak, 0.0f, 1.0f), std::memory_order_relaxed);
}

void detach_audio_source(CustomShaderFilter *f)
{
    if (f->audioTickWeak) {
        obs_source_t *s = obs_weak_source_get_source(f->audioTickWeak);
        if (s) {
            if (f->audioAttached)
                obs_source_remove_audio_capture_callback(s, cs_audio_cb, f);
            obs_source_release(s);
        }
        obs_weak_source_release(f->audioTickWeak);
        f->audioTickWeak = nullptr;
    }
    f->audioAttached = false;
    f->audioAttachedName.clear();
    f->blockRms.store(0.0f, std::memory_order_relaxed);
    f->blockPeak.store(0.0f, std::memory_order_relaxed);
}

void rebuild_prepared_locked(CustomShaderFilter *f, bool forceReload)
{
    std::string vname;
    std::string raw = get_active_raw_source(f->pending.mode, f->pending.builtinId,
                                            f->pending.filePath, f->pending.inlineCode, vname);
    if (!forceReload && raw == f->lastRawSource && vname == f->prepared.virtualName &&
        f->prepared.generation > 0) {
        return;
    }
    f->lastRawSource = raw;
    f->prepared.virtualName = std::move(vname);
    f->prepared.params = parse_params_from_raw(raw, &f->prepared.hlsl, &f->prepared.isFullEffect);
    f->prepared.generation = ++f->generationCounter;
    f->forceReloadPending = false;
    if (raw.empty()) {
        f->compileSucceeded = false;
        f->lastCompileError = "No shader source loaded.";
    }
}

void read_param_values(obs_data_t *s, const std::vector<CachedParam> &params,
                       std::vector<ParamValue> &outValues)
{
    outValues.clear();
    outValues.reserve(params.size());
    for (const auto &p : params) {
        ParamValue pv;
        pv.name = p.name;
        pv.kind = p.kind;
        const char *k = p.propKey.c_str();
        if (p.kind == FX_SHADER_PARAM_INT) {
            obs_data_set_default_int(s, k, static_cast<long long>(std::lround(p.defaultVal[0])));
            pv.i = static_cast<int32_t>(obs_data_get_int(s, k));
        } else if (p.kind == FX_SHADER_PARAM_BOOL) {
            obs_data_set_default_bool(s, k, p.defaultVal[0] >= 0.5f);
            pv.b = obs_data_get_bool(s, k);
        } else if (p.kind == FX_SHADER_PARAM_COLOR) {
            obs_data_set_default_int(s, k, rgba_floats_to_obs_abgr(p.defaultVal));
            obs_color_alpha_to_vec4(static_cast<uint32_t>(obs_data_get_int(s, k)), pv.color);
        } else {
            obs_data_set_default_double(s, k, static_cast<double>(p.defaultVal[0]));
            pv.f = static_cast<float>(obs_data_get_double(s, k));
        }
        outValues.push_back(std::move(pv));
    }
}

void cs_update(void *data, obs_data_t *s)
{
    auto *f = static_cast<CustomShaderFilter *>(data);
    const int mode = static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kShaderMode), 0, 2));
    const int count = static_cast<int>(fx_custom_shader_builtin_count());
    const int builtinId = count > 0 ? static_cast<int>(std::clamp<long long>(obs_data_get_int(s, kBuiltinId), 0, count - 1)) : 0;
    const char *fp = obs_data_get_string(s, kShaderPath);
    const char *sc = obs_data_get_string(s, kShaderCode);
    const char *as = obs_data_get_string(s, kAudioSource);

    ShaderSnapshot next;
    next.mode = mode;
    next.builtinId = builtinId;
    next.filePath = fp ? fp : "";
    next.inlineCode = sc ? sc : "";
    next.audioSourceName = as ? as : "";
    next.audioGain = std::clamp(static_cast<float>(obs_data_get_double(s, kAudioGain)) * 0.01f, 0.0f, 4.0f);
    next.mix = std::clamp(static_cast<float>(obs_data_get_double(s, kMix)) * 0.01f, 0.0f, 1.0f);

    std::lock_guard<std::mutex> lk(f->configMutex);
    const bool forceReload = f->forceReloadPending;
    f->pending.mode = next.mode;
    f->pending.builtinId = next.builtinId;
    f->pending.filePath = std::move(next.filePath);
    f->pending.inlineCode = std::move(next.inlineCode);
    f->pending.audioSourceName = std::move(next.audioSourceName);
    f->pending.audioGain = next.audioGain;
    f->pending.mix = next.mix;
    rebuild_prepared_locked(f, forceReload);
    read_param_values(s, f->prepared.params, f->pending.paramValues);
}

void sync_shader_on_gfx(CustomShaderFilter *f)
{
    PreparedCache prep;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        if (f->prepared.generation == 0 || f->prepared.generation == f->loadedGen)
            return;
        prep = f->prepared;
    }

    if (f->customFx) {
        gs_effect_destroy(f->customFx);
        f->customFx = nullptr;
    }
    f->gfxParams.clear();
    f->pUserParams.clear();
    f->pImage = nullptr;
    f->pElapsed = nullptr;
    f->pLocalTime = nullptr;
    f->pUvSize = nullptr;
    f->pUvPixel = nullptr;
    f->pUvOffset = nullptr;
    f->pUvScale = nullptr;
    f->pRandF = nullptr;
    f->pLoops = nullptr;
    f->pAudioRms = nullptr;
    f->pAudioPeak = nullptr;
    f->pMix = nullptr;
    f->loadedGen = prep.generation;

    if (prep.hlsl.empty()) {
        std::lock_guard<std::mutex> lk(f->configMutex);
        f->compileSucceeded = false;
        f->lastCompileError = "Shader source is empty.";
        return;
    }

    char *err = nullptr;
    gs_effect_t *fx = gs_effect_create(prep.hlsl.c_str(), prep.virtualName.c_str(), &err);
    if (!fx) {
        const std::string errMsg = err ? err : "Unknown HLSL compile error.";
        blog(LOG_DEBUG, "[obs-plexus-fx] custom shader compile failed (%s): %s",
             prep.virtualName.c_str(), errMsg.c_str());
        bfree(err);
        std::lock_guard<std::mutex> lk(f->configMutex);
        f->compileSucceeded = false;
        f->lastCompileError = errMsg;
        return;
    }
    bfree(err);

    f->customFx = fx;
    f->pImage = gs_effect_get_param_by_name(fx, "image");
    if (!f->pImage)
        f->pImage = gs_effect_get_param_by_name(fx, "fx_input");
    f->pElapsed = gs_effect_get_param_by_name(fx, "elapsed_time");
    f->pLocalTime = gs_effect_get_param_by_name(fx, "local_time");
    f->pUvSize = gs_effect_get_param_by_name(fx, "uv_size");
    f->pUvPixel = gs_effect_get_param_by_name(fx, "uv_pixel_interval");
    f->pUvOffset = gs_effect_get_param_by_name(fx, "uv_offset");
    f->pUvScale = gs_effect_get_param_by_name(fx, "uv_scale");
    f->pRandF = gs_effect_get_param_by_name(fx, "rand_f");
    f->pLoops = gs_effect_get_param_by_name(fx, "loops");
    f->pAudioRms = gs_effect_get_param_by_name(fx, "audio_rms");
    f->pAudioPeak = gs_effect_get_param_by_name(fx, "audio_peak");
    f->pMix = gs_effect_get_param_by_name(fx, "plexus_shader_mix");

    f->gfxParams = prep.params;
    f->pUserParams.reserve(f->gfxParams.size());
    for (const auto &p : f->gfxParams)
        f->pUserParams.push_back(gs_effect_get_param_by_name(fx, p.name.c_str()));

    std::lock_guard<std::mutex> lk(f->configMutex);
    f->compileSucceeded = true;
    f->lastCompileError.clear();
}

void *cs_create(obs_data_t *s, obs_source_t *source)
{
    auto *f = new CustomShaderFilter();
    f->source = source;
    cs_update(f, s);
    return f;
}

void cs_destroy(void *data)
{
    auto *f = static_cast<CustomShaderFilter *>(data);
    detach_audio_source(f);
    obs_enter_graphics();
    if (f->customFx) {
        gs_effect_destroy(f->customFx);
        f->customFx = nullptr;
    }
    destroy_target(f->input);
    obs_leave_graphics();
    delete f;
}

void cs_defaults(obs_data_t *s)
{
    obs_data_set_default_int(s, kShaderMode, 0);
    obs_data_set_default_int(s, kBuiltinId, 0);
    obs_data_set_default_string(s, kShaderPath, "");
    const char *defInline = fx_custom_shader_builtin_source(0);
    obs_data_set_default_string(s, kShaderCode, defInline ? defInline : "");
    obs_data_set_default_string(s, kAudioSource, "");
    obs_data_set_default_double(s, kAudioGain, 100.0);
    obs_data_set_default_double(s, kMix, 100.0);
}

void refresh_status_banner(CustomShaderFilter *f, obs_properties_t *props)
{
    obs_property_t *st = obs_properties_get(props, kCompileStatus);
    if (!st)
        return;
    bool ok = false;
    std::string err;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        ok = f->compileSucceeded;
        err = f->lastCompileError;
    }
    if (ok) {
        obs_property_set_description(st, obs_module_text("Shader.Status.OK"));
        obs_property_text_set_info_type(st, OBS_TEXT_INFO_NORMAL);
    } else if (!err.empty()) {
        std::string msg = std::string(obs_module_text("Shader.Status.ErrorPrefix")) + " " + err;
        obs_property_set_description(st, msg.c_str());
        obs_property_text_set_info_type(st, OBS_TEXT_INFO_ERROR);
    } else {
        obs_property_set_description(st, obs_module_text("Shader.Status.Pending"));
        obs_property_text_set_info_type(st, OBS_TEXT_INFO_NORMAL);
    }
}

void populate_dynamic_params_group(obs_properties_t *groupProps, const std::vector<CachedParam> &params,
                                   obs_data_t *s)
{
    // Remove any existing properties first (when rebuilt on callback).
    std::vector<std::string> existing;
    for (obs_property_t *p = obs_properties_first(groupProps); p != nullptr; obs_property_next(&p)) {
        if (const char *n = obs_property_name(p))
            existing.emplace_back(n);
    }
    for (const auto &n : existing)
        obs_properties_remove_by_name(groupProps, n.c_str());

    if (params.empty()) {
        obs_property_t *info = obs_properties_add_text(groupProps, "up_none",
                                                       obs_module_text("Shader.NoUserParams"),
                                                       OBS_TEXT_INFO);
        obs_property_text_set_info_type(info, OBS_TEXT_INFO_NORMAL);
        return;
    }

    for (const auto &p : params) {
        const char *k = p.propKey.c_str();
        const char *lbl = p.label.empty() ? p.name.c_str() : p.label.c_str();
        if (p.kind == FX_SHADER_PARAM_INT) {
            const int mn = static_cast<int>(std::floor(p.minVal));
            const int mx = std::max(mn + 1, static_cast<int>(std::ceil(p.maxVal)));
            const int st = std::max(1, static_cast<int>(std::lround(p.stepVal)));
            if (s)
                obs_data_set_default_int(s, k, static_cast<long long>(std::lround(p.defaultVal[0])));
            obs_properties_add_int_slider(groupProps, k, lbl, mn, mx, st);
        } else if (p.kind == FX_SHADER_PARAM_BOOL) {
            if (s)
                obs_data_set_default_bool(s, k, p.defaultVal[0] >= 0.5f);
            obs_properties_add_bool(groupProps, k, lbl);
        } else if (p.kind == FX_SHADER_PARAM_COLOR) {
            if (s)
                obs_data_set_default_int(s, k, rgba_floats_to_obs_abgr(p.defaultVal));
            obs_properties_add_color_alpha(groupProps, k, lbl);
        } else {
            const double mn = static_cast<double>(p.minVal);
            const double mx = std::max(mn + 0.001, static_cast<double>(p.maxVal));
            const double st = std::max(0.0001, static_cast<double>(p.stepVal));
            if (s)
                obs_data_set_default_double(s, k, static_cast<double>(p.defaultVal[0]));
            obs_properties_add_float_slider(groupProps, k, lbl, mn, mx, st);
        }
    }
}

void update_mode_visibility(obs_properties_t *props, obs_data_t *s)
{
    const int mode = static_cast<int>(obs_data_get_int(s, kShaderMode));
    auto setVis = [props](const char *n, bool v) {
        if (obs_property_t *p = obs_properties_get(props, n))
            obs_property_set_visible(p, v);
    };
    setVis(kBuiltinId, mode == 0);
    setVis("copy_to_inline", mode == 0);
    setVis(kShaderCode, mode == 1);
    setVis(kShaderPath, mode == 2);
    setVis("reload_shader_now", mode == 2);
}

bool on_shader_source_changed(void *priv, obs_properties_t *props, obs_property_t *, obs_data_t *s)
{
    auto *f = static_cast<CustomShaderFilter *>(priv);
    update_mode_visibility(props, s);

    const int mode = static_cast<int>(obs_data_get_int(s, kShaderMode));
    const int builtinId = static_cast<int>(obs_data_get_int(s, kBuiltinId));
    const char *fp = obs_data_get_string(s, kShaderPath);
    const char *sc = obs_data_get_string(s, kShaderCode);
    std::string vname;
    std::string raw = get_active_raw_source(mode, builtinId, fp ? fp : "", sc ? sc : "", vname);
    std::vector<CachedParam> params = parse_params_from_raw(raw);

    if (obs_property_t *gp = obs_properties_get(props, kParamsGroup)) {
        if (obs_properties_t *content = obs_property_group_content(gp))
            populate_dynamic_params_group(content, params, s);
    }
    refresh_status_banner(f, props);
    return true;
}

bool on_copy_starter_clicked(obs_properties_t *props, obs_property_t *, void *data)
{
    auto *f = static_cast<CustomShaderFilter *>(data);
    obs_data_t *s = obs_source_get_settings(f->source);
    if (!s)
        return false;
    const uint32_t idx = static_cast<uint32_t>(std::max<long long>(0, obs_data_get_int(s, kBuiltinId)));
    const char *src = fx_custom_shader_builtin_source(idx);
    obs_data_set_string(s, kShaderCode, src ? src : "");
    obs_data_set_int(s, kShaderMode, 1);
    obs_source_update(f->source, s);
    update_mode_visibility(props, s);
    obs_data_release(s);
    refresh_status_banner(f, props);
    return true;
}

bool on_reload_clicked(obs_properties_t *props, obs_property_t *, void *data)
{
    auto *f = static_cast<CustomShaderFilter *>(data);
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        f->forceReloadPending = true;
    }
    obs_data_t *s = obs_source_get_settings(f->source);
    if (s) {
        obs_source_update(f->source, s);
        std::vector<CachedParam> params;
        {
            std::lock_guard<std::mutex> lk(f->configMutex);
            params = f->prepared.params;
        }
        if (obs_property_t *gp = obs_properties_get(props, kParamsGroup)) {
            if (obs_properties_t *content = obs_property_group_content(gp))
                populate_dynamic_params_group(content, params, s);
        }
        obs_data_release(s);
    }
    refresh_status_banner(f, props);
    return true;
}

obs_properties_t *cs_properties(void *data)
{
    auto *f = static_cast<CustomShaderFilter *>(data);
    obs_properties_t *props = obs_properties_create();

    obs_property_t *mode = obs_properties_add_list(props, kShaderMode, obs_module_text("Shader.Mode"),
                                                   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(mode, obs_module_text("Shader.Mode.Builtin"), 0);
    obs_property_list_add_int(mode, obs_module_text("Shader.Mode.Inline"), 1);
    obs_property_list_add_int(mode, obs_module_text("Shader.Mode.File"), 2);
    obs_property_set_modified_callback2(mode, on_shader_source_changed, f);

    obs_property_t *bl = obs_properties_add_list(props, kBuiltinId, obs_module_text("Shader.Builtin"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
    const uint32_t bCount = fx_custom_shader_builtin_count();
    for (uint32_t i = 0; i < bCount; ++i) {
        const char *bn = fx_custom_shader_builtin_name(i);
        obs_property_list_add_int(bl, bn ? bn : "Starter", static_cast<long long>(i));
    }
    obs_property_set_modified_callback2(bl, on_shader_source_changed, f);

    obs_properties_add_button2(props, "copy_to_inline", obs_module_text("Shader.CopyToInline"),
                               on_copy_starter_clicked, f);

    char *exDir = obs_module_file("shaders/examples");
    obs_property_t *fp = obs_properties_add_path(
        props, kShaderPath, obs_module_text("Shader.FilePath"), OBS_PATH_FILE,
        "OBS Shaders (*.shader *.effect *.hlsl);;All Files (*.*)", exDir ? exDir : "");
    bfree(exDir);
    obs_property_set_modified_callback2(fp, on_shader_source_changed, f);
    obs_properties_add_button2(props, "reload_shader_now", obs_module_text("Shader.ReloadNow"),
                               on_reload_clicked, f);

    obs_property_t *code = obs_properties_add_text(props, kShaderCode, obs_module_text("Shader.InlineCode"),
                                                   OBS_TEXT_MULTILINE);
    obs_property_text_set_monospace(code, true);
    obs_property_set_modified_callback2(code, on_shader_source_changed, f);

    obs_property_t *status = obs_properties_add_text(props, kCompileStatus,
                                                     obs_module_text("Shader.Status.Pending"),
                                                     OBS_TEXT_INFO);
    obs_property_text_set_info_word_wrap(status, true);

    obs_properties_t *pg = obs_properties_create();
    std::vector<CachedParam> curParams;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        curParams = f->prepared.params;
    }
    obs_data_t *s = obs_source_get_settings(f->source);
    populate_dynamic_params_group(pg, curParams, s);
    obs_properties_add_group(props, kParamsGroup, obs_module_text("Shader.ParamsGroup"),
                             OBS_GROUP_NORMAL, pg);

    obs_property_t *as = obs_properties_add_list(props, kAudioSource, obs_module_text("Shader.AudioSource"),
                                                 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
    add_audio_source_entries(as, true);
    obs_properties_add_float_slider(props, kAudioGain, obs_module_text("Shader.AudioGain"), 0.0, 400.0, 5.0);
    obs_properties_add_float_slider(props, kMix, obs_module_text("Common.Mix"), 0.0, 100.0, 1.0);

    if (s) {
        update_mode_visibility(props, s);
        obs_data_release(s);
    }
    refresh_status_banner(f, props);
    return props;
}

void cs_tick(void *data, float seconds)
{
    auto *f = static_cast<CustomShaderFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    f->width.store(target ? obs_source_get_base_width(target) : 0, std::memory_order_relaxed);
    f->height.store(target ? obs_source_get_base_height(target) : 0, std::memory_order_relaxed);

    const float dt = std::clamp(seconds, 0.0f, 0.25f);
    if (dt > 0.0f) {
        float t = f->elapsedSec.load(std::memory_order_relaxed) + dt;
        if (t > 36000.0f)
            t = std::fmod(t, 36000.0f);
        f->elapsedSec.store(t, std::memory_order_relaxed);
    }

    int mode = 0;
    std::string filePath;
    std::string wantAudio;
    float audioGain = 1.0f;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        mode = f->pending.mode;
        filePath = f->pending.filePath;
        wantAudio = f->pending.audioSourceName;
        audioGain = f->pending.audioGain;
    }

    // Smooth lock-free audio RMS/Peak envelope
    const float rawRms = std::clamp(f->blockRms.load(std::memory_order_relaxed) * audioGain, 0.0f, 1.0f);
    const float rawPeak = std::clamp(f->blockPeak.load(std::memory_order_relaxed) * audioGain, 0.0f, 1.0f);
    const float prevRms = f->smoothRms.load(std::memory_order_relaxed);
    const float prevPeak = f->smoothPeak.load(std::memory_order_relaxed);
    const float alphaRms = (rawRms > prevRms) ? 0.55f : 0.14f;
    const float alphaPeak = (rawPeak > prevPeak) ? 0.80f : 0.10f;
    f->smoothRms.store(prevRms + (rawRms - prevRms) * alphaRms, std::memory_order_relaxed);
    f->smoothPeak.store(prevPeak + (rawPeak - prevPeak) * alphaPeak, std::memory_order_relaxed);

    // Tick-only unlocked audio source weak-ref resolver (matches SourceMirror leaf-lock pattern)
    if (wantAudio != f->audioAttachedName) {
        detach_audio_source(f);
        if (!wantAudio.empty()) {
            obs_source_t *s = obs_get_source_by_name(wantAudio.c_str());
            if (s) {
                if (!obs_source_removed(s) && s != f->source &&
                    (obs_source_get_output_flags(s) & OBS_SOURCE_AUDIO) != 0) {
                    f->audioTickWeak = obs_source_get_weak_source(s);
                    obs_source_add_audio_capture_callback(s, cs_audio_cb, f);
                    f->audioAttached = true;
                    f->audioAttachedName = wantAudio;
                }
                obs_source_release(s);
            }
        }
    } else if (f->audioTickWeak) {
        obs_source_t *s = obs_weak_source_get_source(f->audioTickWeak);
        if (!s || obs_source_removed(s)) {
            if (s)
                obs_source_release(s);
            detach_audio_source(f);
        } else {
            obs_source_release(s);
        }
    }

    // 1 Hz automatic file mtime hot-reload check in File mode
    if (mode == 2 && !filePath.empty()) {
        if (filePath != f->watchedFilePath) {
            f->watchedFilePath = filePath;
            f->lastFileMtime = query_file_mtime(filePath);
            f->filePollAccum = 0.0f;
        } else {
            f->filePollAccum += dt;
            if (f->filePollAccum >= 1.0f) {
                f->filePollAccum = 0.0f;
                const int64_t mt = query_file_mtime(filePath);
                if (mt != 0 && mt != f->lastFileMtime) {
                    f->lastFileMtime = mt;
                    std::lock_guard<std::mutex> lk(f->configMutex);
                    rebuild_prepared_locked(f, true);
                }
            }
        }
    } else {
        f->watchedFilePath.clear();
        f->lastFileMtime = 0;
        f->filePollAccum = 0.0f;
    }
}

enum gs_color_space cs_get_color_space(void *data, size_t count,
                                       const enum gs_color_space *preferred)
{
    auto *f = static_cast<CustomShaderFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void cs_render(void *data, gs_effect_t *)
{
    auto *f = static_cast<CustomShaderFilter *>(data);
    obs_source_t *target = obs_filter_get_target(f->source);
    const uint32_t w = target ? obs_source_get_base_width(target) : 0;
    const uint32_t h = target ? obs_source_get_base_height(target) : 0;
    f->width.store(w, std::memory_order_relaxed);
    f->height.store(h, std::memory_order_relaxed);

    if (w == 0 || h == 0) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    sync_shader_on_gfx(f);

    float mix = 1.0f;
    std::vector<ParamValue> vals;
    {
        std::lock_guard<std::mutex> lk(f->configMutex);
        mix = f->pending.mix;
        vals = f->pending.paramValues;
    }

    if (!f->customFx || mix <= 0.001f) {
        obs_source_skip_video_filter(f->source);
        return;
    }

    const enum gs_color_format fmt = pick_target_format(cs_get_color_space(f, 0, nullptr));
    if (!capture_filter_input(f->source, f->input, w, h, fmt))
        return;
    gs_texture_t *srcTex = f->input ? gs_texrender_get_texture(f->input) : nullptr;
    if (!srcTex)
        return;

    const float wf = static_cast<float>(w);
    const float hf = static_cast<float>(h);
    const float t = f->elapsedSec.load(std::memory_order_relaxed);
    uint32_t seed = f->randSeed.load(std::memory_order_relaxed) * 1664525u + 1013904223u;
    f->randSeed.store(seed, std::memory_order_relaxed);
    const float randF = static_cast<float>(seed & 0x00FFFFFFu) / static_cast<float>(0x01000000u);

    vec2 uvSize = {wf, hf};
    vec2 uvPixel = {1.0f / wf, 1.0f / hf};
    vec2 uvOffset = {0.0f, 0.0f};
    vec2 uvScale = {1.0f, 1.0f};

    if (f->pImage)
        gs_effect_set_texture(f->pImage, srcTex);
    if (f->pElapsed)
        gs_effect_set_float(f->pElapsed, t);
    if (f->pLocalTime)
        gs_effect_set_float(f->pLocalTime, std::fmod(t, 60.0f));
    if (f->pUvSize)
        gs_effect_set_vec2(f->pUvSize, &uvSize);
    if (f->pUvPixel)
        gs_effect_set_vec2(f->pUvPixel, &uvPixel);
    if (f->pUvOffset)
        gs_effect_set_vec2(f->pUvOffset, &uvOffset);
    if (f->pUvScale)
        gs_effect_set_vec2(f->pUvScale, &uvScale);
    if (f->pRandF)
        gs_effect_set_float(f->pRandF, randF);
    if (f->pLoops)
        gs_effect_set_int(f->pLoops, static_cast<int>(t / 60.0f));
    if (f->pAudioRms)
        gs_effect_set_float(f->pAudioRms, f->smoothRms.load(std::memory_order_relaxed));
    if (f->pAudioPeak)
        gs_effect_set_float(f->pAudioPeak, f->smoothPeak.load(std::memory_order_relaxed));
    if (f->pMix)
        gs_effect_set_float(f->pMix, mix);

    const size_t pCount = std::min(f->gfxParams.size(), f->pUserParams.size());
    for (size_t i = 0; i < pCount; ++i) {
        gs_eparam_t *ep = f->pUserParams[i];
        if (!ep)
            continue;
        const auto &cp = f->gfxParams[i];
        const ParamValue *found = nullptr;
        for (const auto &pv : vals) {
            if (pv.name == cp.name) {
                found = &pv;
                break;
            }
        }
        if (cp.kind == FX_SHADER_PARAM_INT) {
            gs_effect_set_int(ep, found ? found->i : static_cast<int>(std::lround(cp.defaultVal[0])));
        } else if (cp.kind == FX_SHADER_PARAM_BOOL) {
            gs_effect_set_bool(ep, found ? found->b : (cp.defaultVal[0] >= 0.5f));
        } else if (cp.kind == FX_SHADER_PARAM_COLOR) {
            vec4 cv = found ? found->color
                            : vec4{cp.defaultVal[0], cp.defaultVal[1], cp.defaultVal[2], cp.defaultVal[3]};
            gs_effect_set_vec4(ep, &cv);
        } else {
            gs_effect_set_float(ep, found ? found->f : cp.defaultVal[0]);
        }
    }

    while (gs_effect_loop(f->customFx, "Draw"))
        gs_draw_sprite(srcTex, 0, w, h);
}

} // namespace

void register_plexus_fx_custom_shader_filter()
{
    static obs_source_info info{};
    info.id = kSourceId;
    info.type = OBS_SOURCE_TYPE_FILTER;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return obs_module_text("Shader.Name"); };
    info.create = cs_create;
    info.destroy = cs_destroy;
    info.update = cs_update;
    info.get_defaults = cs_defaults;
    info.get_properties = cs_properties;
    info.video_tick = cs_tick;
    info.video_render = cs_render;
    info.video_get_color_space = cs_get_color_space;
    obs_register_source(&info);
}
