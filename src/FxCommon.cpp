#include "FxCommon.hpp"

#include <util/bmem.h>
#include <unordered_set>

namespace plexus::fx {
namespace {

thread_local std::unordered_set<obs_source_t *> g_active_render_set;

struct TreeSearchCtx {
    obs_source_t *needle = nullptr;
    bool found = false;
};

void tree_search_cb(obs_source_t *, obs_source_t *child, void *param)
{
    auto *ctx = static_cast<TreeSearchCtx *>(param);
    if (ctx->found || !child)
        return;
    if (child == ctx->needle) {
        ctx->found = true;
        return;
    }
}

bool add_source_cb(void *data, obs_source_t *source)
{
    auto *list = static_cast<obs_property_t *>(data);
    if (!source || (obs_source_get_output_flags(source) & OBS_SOURCE_VIDEO) == 0)
        return true;
    const char *name = obs_source_get_name(source);
    if (name && *name)
        obs_property_list_add_string(list, name, name);
    return true;
}

bool add_audio_source_cb(void *data, obs_source_t *source)
{
    auto *list = static_cast<obs_property_t *>(data);
    if (!source || (obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO) == 0)
        return true;
    const char *name = obs_source_get_name(source);
    if (name && *name)
        obs_property_list_add_string(list, name, name);
    return true;
}

} // namespace

enum gs_color_format pick_target_format(enum gs_color_space cs)
{
    return (cs == GS_CS_709_EXTENDED || cs == GS_CS_709_SCRGB) ? GS_RGBA16F : GS_RGBA;
}

gs_texrender_t *ensure_target(gs_texrender_t *&slot, enum gs_color_format fmt)
{
    if (slot && gs_texrender_get_format(slot) != fmt) {
        gs_texrender_destroy(slot);
        slot = nullptr;
    }
    if (!slot)
        slot = gs_texrender_create(fmt, GS_ZS_NONE);
    return slot;
}

void destroy_target(gs_texrender_t *&slot)
{
    if (slot) {
        gs_texrender_destroy(slot);
        slot = nullptr;
    }
}

gs_effect_t *load_effect_checked(const char *rel_path)
{
    char *path = obs_module_file(rel_path);
    if (!path) {
        blog(LOG_ERROR, "[obs-plexus-fx] missing shader file: %s", rel_path);
        return nullptr;
    }
    char *err = nullptr;
    gs_effect_t *fx = gs_effect_create_from_file(path, &err);
    if (!fx) {
        blog(LOG_ERROR, "[obs-plexus-fx] shader compile failed '%s': %s", path,
             err ? err : "unknown error");
    }
    bfree(err);
    bfree(path);
    return fx;
}

bool render_effect_pass(gs_texrender_t *&dst_slot, gs_texture_t *src_hint, gs_effect_t *fx,
                        const char *tech, uint32_t w, uint32_t h, enum gs_color_format fmt)
{
    if (!fx || w == 0 || h == 0)
        return false;
    gs_texrender_t *dst = ensure_target(dst_slot, fmt);
    if (!dst)
        return false;
    gs_texrender_reset(dst);
    if (!gs_texrender_begin(dst, w, h))
        return false;
    const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
    gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
    gs_ortho(0.0f, static_cast<float>(w), 0.0f, static_cast<float>(h), -100.0f, 100.0f);
    while (gs_effect_loop(fx, tech))
        gs_draw_sprite(src_hint, 0, w, h);
    gs_blend_state_pop();
    gs_texrender_end(dst);
    return true;
}

bool capture_filter_input(obs_source_t *filter_src, gs_texrender_t *&input_slot,
                          uint32_t w, uint32_t h, enum gs_color_format fmt)
{
    if (!filter_src || w == 0 || h == 0)
        return false;
    if (!obs_source_process_filter_begin(filter_src, fmt, OBS_ALLOW_DIRECT_RENDERING))
        return false;
    gs_texrender_t *dst = ensure_target(input_slot, fmt);
    if (!dst) {
        obs_source_skip_video_filter(filter_src);
        return false;
    }
    gs_texrender_reset(dst);
    if (!gs_texrender_begin(dst, w, h)) {
        obs_source_skip_video_filter(filter_src);
        return false;
    }
    const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
    gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
    gs_ortho(0.0f, static_cast<float>(w), 0.0f, static_cast<float>(h), -100.0f, 100.0f);
    obs_source_process_filter_tech_end(filter_src, obs_get_base_effect(OBS_EFFECT_DEFAULT),
                                       w, h, "Draw");
    gs_blend_state_pop();
    gs_texrender_end(dst);
    return true;
}

bool source_tree_contains(obs_source_t *root, obs_source_t *needle)
{
    if (!root || !needle)
        return false;
    if (root == needle)
        return true;
    TreeSearchCtx ctx{needle, false};
    obs_source_enum_active_tree(root, tree_search_cb, &ctx);
    return ctx.found;
}

bool render_external_source_safe(obs_source_t *self_source, const std::string &name,
                                 gs_texrender_t *&slot, uint32_t out_w, uint32_t out_h,
                                 enum gs_color_format fmt, gs_texture_t **out_tex,
                                 uint32_t *out_src_w, uint32_t *out_src_h)
{
    if (out_tex)
        *out_tex = nullptr;
    if (name.empty() || out_w == 0 || out_h == 0)
        return false;

    obs_source_t *ext = obs_get_source_by_name(name.c_str());
    if (!ext)
        return false;

    obs_source_t *parent = self_source ? obs_filter_get_parent(self_source) : nullptr;
    const bool cycle = (ext == self_source) || (parent && ext == parent) ||
                       obs_source_removed(ext) || active_render_contains(ext) ||
                       (parent && source_tree_contains(ext, parent)) ||
                       (!parent && self_source && source_tree_contains(ext, self_source));
    if (cycle) {
        obs_source_release(ext);
        return false;
    }

    const uint32_t sw = obs_source_get_width(ext);
    const uint32_t sh = obs_source_get_height(ext);
    if (sw == 0 || sh == 0) {
        obs_source_release(ext);
        return false;
    }

    const uint32_t rw = out_w > 0 ? out_w : sw;
    const uint32_t rh = out_h > 0 ? out_h : sh;
    gs_texrender_t *dst = ensure_target(slot, fmt);
    if (!dst) {
        obs_source_release(ext);
        return false;
    }
    gs_texrender_reset(dst);
    if (!gs_texrender_begin(dst, rw, rh)) {
        obs_source_release(ext);
        return false;
    }

    {
        ActiveRenderGuard guard(ext);
        const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
        gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
        gs_blend_state_push();
        gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
        gs_ortho(0.0f, static_cast<float>(rw), 0.0f, static_cast<float>(rh), -100.0f, 100.0f);
        gs_matrix_push();
        gs_matrix_scale3f(static_cast<float>(rw) / static_cast<float>(sw),
                          static_cast<float>(rh) / static_cast<float>(sh), 1.0f);
        obs_source_video_render(ext);
        gs_matrix_pop();
        gs_blend_state_pop();
    }
    gs_texrender_end(dst);
    obs_source_release(ext);

    if (out_tex)
        *out_tex = gs_texrender_get_texture(dst);
    if (out_src_w)
        *out_src_w = sw;
    if (out_src_h)
        *out_src_h = sh;
    return out_tex ? (*out_tex != nullptr) : true;
}

void add_video_source_entries(obs_property_t *list, bool include_blank)
{
    if (include_blank)
        obs_property_list_add_string(list, "", "");
    obs_enum_sources(add_source_cb, list);
    obs_enum_scenes(add_source_cb, list);
}

void add_audio_source_entries(obs_property_t *list, bool include_blank)
{
    if (include_blank)
        obs_property_list_add_string(list, "", "");
    obs_enum_sources(add_audio_source_cb, list);
}

uint32_t argb_to_obs_abgr(uint32_t argb)
{
    const uint32_t a = (argb >> 24) & 0xFFu;
    const uint32_t r = (argb >> 16) & 0xFFu;
    const uint32_t g = (argb >> 8) & 0xFFu;
    const uint32_t b = argb & 0xFFu;
    return (a << 24) | (b << 16) | (g << 8) | r;
}

void obs_abgr_to_rgb_floats(uint32_t abgr, float out_rgb[3])
{
    out_rgb[0] = static_cast<float>(abgr & 0xFFu) / 255.0f;
    out_rgb[1] = static_cast<float>((abgr >> 8) & 0xFFu) / 255.0f;
    out_rgb[2] = static_cast<float>((abgr >> 16) & 0xFFu) / 255.0f;
}

vec4 obs_abgr_to_vec4_with_alpha(uint32_t abgr, float alpha_01)
{
    vec4 v{};
    obs_abgr_to_rgb_floats(abgr, &v.x);
    v.w = alpha_01;
    return v;
}

bool active_render_contains(obs_source_t *src)
{
    return src && g_active_render_set.count(src) > 0;
}

void active_render_insert(obs_source_t *src)
{
    if (src)
        g_active_render_set.insert(src);
}

void active_render_erase(obs_source_t *src)
{
    if (src)
        g_active_render_set.erase(src);
}

} // namespace plexus::fx
