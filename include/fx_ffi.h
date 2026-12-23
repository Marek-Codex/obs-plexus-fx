#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FX_MAX_JFA_STEPS 12

/* -------------------- 3D Transform -------------------- */

typedef struct FxTransform3DInput {
    int32_t mode;          /* 0=Perspective, 1=Orthographic, 2=CornerPin */
    uint32_t width;
    uint32_t height;
    float pitch_deg;
    float yaw_deg;
    float roll_deg;
    float pos_x;           /* fraction of frame width */
    float pos_y;           /* fraction of frame height */
    float pos_z;           /* positive pushes away */
    float scale_x;
    float scale_y;
    float shear_x;
    float shear_y;
    float pivot_x;         /* 0..1 */
    float pivot_y;         /* 0..1 */
    float fov_deg;         /* 10..130 */
    float corners_uv[8];   /* tl_x, tl_y, tr_x, tr_y, br_x, br_y, bl_x, bl_y */
    bool backface_cull;
    bool auto_expand;
} FxTransform3DInput;

typedef struct FxTransform3DPlan {
    bool valid;
    bool culled;
    bool is_identity;
    uint32_t pad_x;
    uint32_t pad_y;
    uint32_t out_width;
    uint32_t out_height;
    float h_inv_row0[4];
    float h_inv_row1[4];
    float h_inv_row2[4];
    float depth_row[4];
} FxTransform3DPlan;

typedef struct FxTransform3DPreset {
    uint32_t id;
    int32_t mode;
    float pitch_deg;
    float yaw_deg;
    float roll_deg;
    float pos_x;
    float pos_y;
    float pos_z;
    float scale_x;
    float scale_y;
    float shear_x;
    float shear_y;
    float fov_deg;
    float depth_shade;     /* 0..1 */
    bool backface_cull;
    bool auto_expand;
} FxTransform3DPreset;

bool fx_solve_transform3d(const FxTransform3DInput *input, FxTransform3DPlan *out);
uint32_t fx_transform3d_preset_count(void);
bool fx_transform3d_get_preset(uint32_t id, FxTransform3DPreset *out);

/* -------------------- Shape & Mask -------------------- */

typedef struct FxShapeMaskPreset {
    uint32_t id;
    int32_t shape;         /* 0=RoundedRect,1=CircleEllipse,2=Squircle,3=Polygon,4=Star,5=GradientWipe,6=DynamicSource,7=Heart,8=ImageFile */
    float center_x;        /* 0..100 */
    float center_y;        /* 0..100 */
    float width_pct;       /* 0..150 */
    float height_pct;      /* 0..150 */
    bool lock_aspect;
    float rotation_deg;
    float corner_pct;      /* 0..100 */
    float squircle_n;      /* 2..8 */
    int32_t sides;         /* 3..12 */
    float star_inner;      /* 0.1..0.95 */
    float feather_px;
    float angle_deg;
    bool invert;
    int32_t mask_action;   /* 0=AlphaCutout, 1=Adjustment */
    float adj_brightness;  /* -100..100 */
    float adj_contrast;    /* -100..100 */
    float adj_saturation;  /* -100..100 */
    float adj_hue_deg;     /* -180..180 */
} FxShapeMaskPreset;

uint32_t fx_shape_mask_preset_count(void);
bool fx_shape_mask_get_preset(uint32_t id, FxShapeMaskPreset *out);

/* -------------------- SDF Outline, Glow & Shadow -------------------- */

typedef struct FxSdfInput {
    uint32_t base_width;
    uint32_t base_height;
    bool expand_bounds;
    bool half_res;
    bool outline_enabled;
    int32_t outline_align; /* 0=Outside, 1=Center, 2=Inside */
    float outline_width;
    bool outer_glow_enabled;
    float outer_glow_radius;
    bool inner_glow_enabled;
    float inner_glow_radius;
    bool shadow_enabled;
    float shadow_offset_x;
    float shadow_offset_y;
    float shadow_blur;
    float shadow_spread;
} FxSdfInput;

typedef struct FxSdfPlan {
    bool active;
    uint32_t pad_x;
    uint32_t pad_y;
    uint32_t out_width;
    uint32_t out_height;
    uint32_t jfa_width;
    uint32_t jfa_height;
    float jfa_scale;
    int32_t step_count;
    float steps[FX_MAX_JFA_STEPS];
    float max_outside_px;
    float max_inside_px;
} FxSdfPlan;

typedef struct FxSdfPreset {
    uint32_t id;
    bool outline_enabled;
    int32_t outline_align;
    float outline_width;
    uint32_t outline_color1_argb;
    uint32_t outline_color2_argb;
    bool outline_gradient;
    float outline_grad_angle;
    float outline_opacity;
    bool outer_glow_enabled;
    uint32_t outer_glow_color_argb;
    float outer_glow_radius;
    float outer_glow_intensity;
    bool inner_glow_enabled;
    uint32_t inner_glow_color_argb;
    float inner_glow_radius;
    float inner_glow_intensity;
    bool shadow_enabled;
    uint32_t shadow_color_argb;
    float shadow_offset_x;
    float shadow_offset_y;
    float shadow_blur;
    float shadow_spread;
    float shadow_opacity;
    bool expand_bounds;
} FxSdfPreset;

bool fx_plan_sdf(const FxSdfInput *input, FxSdfPlan *out);
uint32_t fx_sdf_preset_count(void);
bool fx_sdf_get_preset(uint32_t id, FxSdfPreset *out);

/* -------------------- Color Grade & .cube LUT -------------------- */

typedef struct FxColorGradeInput {
    float exposure_ev;       /* -4..4 */
    float contrast;          /* -100..100 */
    float highlights;        /* -100..100 */
    float shadows;           /* -100..100 */
    float temperature;       /* -100..100 */
    float tint;              /* -100..100 */
    float vibrance;          /* -100..100 */
    float saturation;        /* -100..100 */
    float vignette;          /* -100..100 */
    float sharpen;           /* 0..100 */
    float highlight_rolloff; /* 0..100 */
    float lift_rgb[3];       /* -0.5..0.5 */
    float gamma_rgb[3];      /* 0.5..2.0 */
    float gain_rgb[3];       /* 0.2..2.5 */
    float split_shadow_rgb[3];
    float split_highlight_rgb[3];
    float split_strength;    /* 0..100 */
    bool skin_protect;
    bool lut_active;
    float lut_strength;      /* 0..100 */
    float mix;               /* 0..100 */
} FxColorGradeInput;

typedef struct FxColorGradeUniforms {
    bool is_neutral;
    float exposure_gain;
    float contrast_amount;
    float highlights_amount;
    float shadows_amount;
    float wb_row0[4];
    float wb_row1[4];
    float wb_row2[4];
    float vibrance_amount;
    float saturation_gain;
    float vignette_amount;
    float sharpen_amount;
    float rolloff_amount;
    float lift[4];
    float inv_gamma[4];
    float gain[4];
    float split_shadow[4];
    float split_highlight[4];
    float split_strength;
    float skin_protect;
    float lut_strength;
    float mix_amount;
} FxColorGradeUniforms;

typedef struct FxColorGradePreset {
    uint32_t id;
    float exposure_ev;
    float contrast;
    float highlights;
    float shadows;
    float temperature;
    float tint;
    float vibrance;
    float saturation;
    float vignette;
    float sharpen;
    float highlight_rolloff;
    float lift_rgb[3];
    float gamma_rgb[3];
    float gain_rgb[3];
    uint32_t split_shadow_argb;
    uint32_t split_highlight_argb;
    float split_strength;
    bool skin_protect;
} FxColorGradePreset;

bool fx_build_color_grade_uniforms(const FxColorGradeInput *input, FxColorGradeUniforms *out);
uint32_t fx_color_grade_preset_count(void);
bool fx_color_grade_get_preset(uint32_t id, FxColorGradePreset *out);

typedef struct FxLutBuffer FxLutBuffer;

FxLutBuffer *fx_lut_load(const char *path_utf8);
uint32_t fx_lut_width(const FxLutBuffer *lut);
uint32_t fx_lut_height(const FxLutBuffer *lut);
uint32_t fx_lut_size(const FxLutBuffer *lut);
const float *fx_lut_domain_min(const FxLutBuffer *lut);
const float *fx_lut_domain_max(const FxLutBuffer *lut);
const float *fx_lut_pixels_ptr(const FxLutBuffer *lut);
void fx_lut_free(FxLutBuffer *lut);

/* -------------------- Source Mirror -------------------- */

typedef struct FxMirrorPreset {
    uint32_t id;
    int32_t clone_mode;    /* 0=Specific, 1=Current Program Scene, 2=Previous Program Scene */
    int32_t buffer_mode;   /* 0=Direct, 1=Full (1x), 2=Half (1/2), 3=Quarter (1/4) */
    bool flip_h;
    bool flip_v;
    bool reflection_enabled;
    float top_opacity;     /* 0..100 */
    float fade_height;     /* 10..100 */
    float fade_curve;      /* 0.5..4.0 */
    float opacity;         /* 0..100 */
} FxMirrorPreset;

uint32_t fx_mirror_preset_count(void);
bool fx_mirror_get_preset(uint32_t id, FxMirrorPreset *out);

/* -------------------- Chroma Keyer -------------------- */

typedef struct FxChromaKeyInput {
    float key_color_srgb[3];
    float similarity;          /* 0.01..1.0 */
    float smoothness;          /* 0.005..0.5 */
    float spill;               /* 0..100 */
    float choke_px;            /* -6..6 */
    float feather_px;          /* 0..8 */
    float clip_black;          /* 0..95 */
    float clip_white;          /* 5..100 */
    float shadow_assist;       /* 0..100 */
    float hair_detail;         /* 0..100 */
    float spill_luma_restore;  /* 0..100 */
    float spill_tint_rgb[3];
    float spill_tint_strength; /* 0..100 */
    int32_t view_mode;         /* 0=FinalComposite, 1=AlphaMatteBW, 2=MatteStatus, 3=DespilledRGB */
} FxChromaKeyInput;

typedef struct FxChromaKeyUniforms {
    float key_linear[4];       /* xyz=linear key color, w=1.0 chromatic / 0.0 fallback */
    float u_key[4];            /* xyz=unit screen axis, w=s_key magnitude */
    float u_orth[4];           /* xyz=unit orthogonal axis */
    float sim_low;
    float sim_high;
    float clip_black_01;
    float clip_white_01;
    float shadow_assist_01;
    float hair_detail_01;
    float choke_px;
    float feather_px;
    float spill_01;
    float luma_restore_01;
    float spill_tint_lin[4];   /* xyz=linear tint, w=strength 0..1 */
    int32_t view_mode;
} FxChromaKeyUniforms;

typedef struct FxChromaKeyPreset {
    uint32_t id;
    uint32_t key_color_argb;
    int32_t screen_type;       /* 0=Green, 1=Blue, 2=Magenta, 3=Custom */
    float similarity;
    float smoothness;
    float spill;
    float choke_px;
    float feather_px;
    float clip_black;
    float clip_white;
    float shadow_assist;
    float hair_detail;
    float spill_luma_restore;
} FxChromaKeyPreset;

bool fx_build_chroma_key_uniforms(const FxChromaKeyInput *input, FxChromaKeyUniforms *out);
uint32_t fx_chroma_key_preset_count(void);
bool fx_chroma_key_get_preset(uint32_t id, FxChromaKeyPreset *out);

/* -------------------- Retro & Glitch -------------------- */

typedef struct FxRetroInput {
    float crt_curvature;
    float crt_bezel;
    float scanlines;
    int32_t phosphor_mask;
    float phosphor_strength;
    float halation;
    float vhs_wear;
    float vhs_head_tear;
    float vhs_chroma_bleed;
    float interlace;
    float glitch_amount;
    float chromatic_px;
    float bayer_dither;
    int32_t posterize_levels;
    int32_t palette_mode;
    float palette_dark_rgb[3];
    float palette_light_rgb[3];
    int32_t fps_limit;
    float mix;
} FxRetroInput;

typedef struct FxRetroUniforms {
    bool is_neutral;
    float crt_curvature;
    float crt_bezel;
    float scanlines;
    int32_t phosphor_mask;
    float phosphor_strength;
    float halation;
    float vhs_wear;
    float vhs_head_tear;
    float vhs_chroma_bleed;
    float interlace;
    float glitch_amount;
    float chromatic_px;
    float bayer_dither;
    float posterize_steps;
    int32_t palette_mode;
    float palette_dark[4];
    float palette_light[4];
    float mix_amount;
} FxRetroUniforms;

typedef struct FxRetroPreset {
    uint32_t id;
    float crt_curvature;
    float crt_bezel;
    float scanlines;
    int32_t phosphor_mask;
    float phosphor_strength;
    float halation;
    float vhs_wear;
    float vhs_head_tear;
    float vhs_chroma_bleed;
    float interlace;
    float glitch_amount;
    float chromatic_px;
    float bayer_dither;
    int32_t posterize_levels;
    int32_t palette_mode;
    uint32_t palette_dark_argb;
    uint32_t palette_light_argb;
    int32_t fps_limit;
} FxRetroPreset;

bool fx_build_retro_uniforms(const FxRetroInput *input, FxRetroUniforms *out);
uint32_t fx_retro_preset_count(void);
bool fx_retro_get_preset(uint32_t id, FxRetroPreset *out);

/* -------------------- Custom Shader -------------------- */

#define FX_MAX_SHADER_PARAMS 16
#define FX_SHADER_PARAM_FLOAT 0
#define FX_SHADER_PARAM_INT 1
#define FX_SHADER_PARAM_BOOL 2
#define FX_SHADER_PARAM_COLOR 3

typedef struct FxShaderParam {
    char name[64];
    char label[96];
    int32_t kind;
    float min_val;
    float max_val;
    float step_val;
    float default_val[4];
} FxShaderParam;

typedef struct FxPreparedShader FxPreparedShader;

uint32_t fx_custom_shader_builtin_count(void);
const char *fx_custom_shader_builtin_name(uint32_t id);
const char *fx_custom_shader_builtin_source(uint32_t id);

FxPreparedShader *fx_shader_prepare(const char *source_utf8);
const char *fx_shader_hlsl_ptr(const FxPreparedShader *s);
bool fx_shader_is_full_effect(const FxPreparedShader *s);
uint32_t fx_shader_param_count(const FxPreparedShader *s);
bool fx_shader_get_param(const FxPreparedShader *s, uint32_t index, FxShaderParam *out);
void fx_shader_free(FxPreparedShader *s);

#ifdef __cplusplus
}
#endif
