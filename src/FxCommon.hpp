#pragma once

#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>

#include <cstdint>
#include <string>

namespace plexus::fx {

enum gs_color_format pick_target_format(enum gs_color_space cs);

gs_texrender_t *ensure_target(gs_texrender_t *&slot, enum gs_color_format fmt);
void destroy_target(gs_texrender_t *&slot);
gs_effect_t *load_effect_checked(const char *rel_path);

bool render_effect_pass(gs_texrender_t *&dst_slot, gs_texture_t *src_hint, gs_effect_t *fx,
                        const char *tech, uint32_t w, uint32_t h, enum gs_color_format fmt);

bool capture_filter_input(obs_source_t *filter_src, gs_texrender_t *&input_slot,
                          uint32_t w, uint32_t h, enum gs_color_format fmt);

// Cycle-safe external video source render into `slot` at (out_w, out_h).
// Returns true and sets out_tex/out_src_w/out_src_h when rendered.
bool render_external_source_safe(obs_source_t *self_source, const std::string &name,
                                 gs_texrender_t *&slot, uint32_t out_w, uint32_t out_h,
                                 enum gs_color_format fmt, gs_texture_t **out_tex,
                                 uint32_t *out_src_w = nullptr, uint32_t *out_src_h = nullptr);

// Checks if `needle` appears anywhere inside `root`'s active source tree.
bool source_tree_contains(obs_source_t *root, obs_source_t *needle);

void add_video_source_entries(obs_property_t *list, bool include_blank = true);
void add_audio_source_entries(obs_property_t *list, bool include_blank = true);

// OBS color properties store ABGR (0xAABBGGRR).
uint32_t argb_to_obs_abgr(uint32_t argb);
void obs_abgr_to_rgb_floats(uint32_t abgr, float out_rgb[3]);
vec4 obs_abgr_to_vec4_with_alpha(uint32_t abgr, float alpha_01);

// Thread-local active render set shared across all Plexus FX filters and Source Mirror.
bool active_render_contains(obs_source_t *src);
void active_render_insert(obs_source_t *src);
void active_render_erase(obs_source_t *src);

struct ActiveRenderGuard {
    obs_source_t *src = nullptr;
    explicit ActiveRenderGuard(obs_source_t *s) : src(s)
    {
        if (src)
            active_render_insert(src);
    }
    ~ActiveRenderGuard()
    {
        if (src)
            active_render_erase(src);
    }
    ActiveRenderGuard(const ActiveRenderGuard &) = delete;
    ActiveRenderGuard &operator=(const ActiveRenderGuard &) = delete;
};

} // namespace plexus::fx
