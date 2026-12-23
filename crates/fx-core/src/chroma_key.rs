//! Linear-RGB screen-difference chroma keyer math, orthonormal chroma basis, and presets.

/// Rec.709 linear-RGB luminance weights.
const LUMA_W: [f32; 3] = [0.2126, 0.7152, 0.0722];

/// Converts an sRGB channel value in `[0, 1]` to linear light.
#[inline]
pub fn srgb_to_linear(c: f32) -> f32 {
    let x = c.clamp(0.0, 1.0);
    if x <= 0.04045 {
        x / 12.92
    } else {
        ((x + 0.055) / 1.055).powf(2.4)
    }
}

#[inline]
fn dot3(a: [f32; 3], b: [f32; 3]) -> f32 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}

#[inline]
fn cross3(a: [f32; 3], b: [f32; 3]) -> [f32; 3] {
    [
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    ]
}

#[inline]
fn len3(a: [f32; 3]) -> f32 {
    dot3(a, a).sqrt()
}

#[inline]
fn norm3(a: [f32; 3]) -> [f32; 3] {
    let l = len3(a);
    if l > 1e-6 {
        [a[0] / l, a[1] / l, a[2] / l]
    } else {
        [0.0, 0.0, 0.0]
    }
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxChromaKeyInput {
    pub key_color_srgb: [f32; 3],
    pub similarity: f32,    // 0.01..1.0 (higher removes more near-key colors)
    pub smoothness: f32,    // 0.005..0.5
    pub spill: f32,         // 0..100 (%)
    pub choke_px: f32,      // -6..6 px (+ erodes/shrinks matte, - dilates/grows)
    pub feather_px: f32,    // 0..8 px (alpha-only blur radius)
    pub clip_black: f32,    // 0..95 (%)
    pub clip_white: f32,    // 5..100 (%)
    pub shadow_assist: f32, // 0..100 (%)
    pub hair_detail: f32,   // 0..100 (%)
    pub spill_luma_restore: f32, // 0..100 (%)
    pub spill_tint_rgb: [f32; 3], // sRGB 0..1
    pub spill_tint_strength: f32, // 0..100 (%)
    pub view_mode: i32,     // 0=FinalComposite, 1=AlphaMatteBW, 2=MatteStatus, 3=DespilledRGB
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct FxChromaKeyUniforms {
    /// Linear-RGB key color (`xyz`), `w` = `1.0` if chromatic basis valid, `0.0` for achromatic fallback.
    pub key_linear: [f32; 4],
    /// Unit screen-chroma axis (`xyz`) orthogonal to Rec.709 luma, `w` = `s_key` projection magnitude.
    pub u_key: [f32; 4],
    /// Unit orthogonal chroma axis (`xyz`) orthogonal to both Rec.709 luma and `u_key`.
    pub u_orth: [f32; 4],
    pub sim_low: f32,
    pub sim_high: f32,
    pub clip_black_01: f32,
    pub clip_white_01: f32,
    pub shadow_assist_01: f32,
    pub hair_detail_01: f32,
    pub choke_px: f32,
    pub feather_px: f32,
    pub spill_01: f32,
    pub luma_restore_01: f32,
    /// Linear-RGB ambient spill replacement tint (`xyz`), `w` = tint strength `0..1`.
    pub spill_tint_lin: [f32; 4],
    pub view_mode: i32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxChromaKeyPreset {
    pub id: u32,
    pub key_color_argb: u32,
    pub screen_type: i32, // 0=Green, 1=Blue, 2=Magenta, 3=Custom
    pub similarity: f32,
    pub smoothness: f32,
    pub spill: f32,
    pub choke_px: f32,
    pub feather_px: f32,
    pub clip_black: f32,
    pub clip_white: f32,
    pub shadow_assist: f32,
    pub hair_detail: f32,
    pub spill_luma_restore: f32,
}

pub const CHROMA_KEY_PRESETS: &[FxChromaKeyPreset] = &[
    FxChromaKeyPreset {
        id: 1, // Studio Green Screen
        key_color_argb: 0xFF18C824,
        screen_type: 0,
        similarity: 0.42,
        smoothness: 0.10,
        spill: 80.0,
        choke_px: 0.6,
        feather_px: 0.8,
        clip_black: 6.0,
        clip_white: 94.0,
        shadow_assist: 30.0,
        hair_detail: 35.0,
        spill_luma_restore: 75.0,
    },
    FxChromaKeyPreset {
        id: 2, // Uneven / Wrinkled Green
        key_color_argb: 0xFF18C824,
        screen_type: 0,
        similarity: 0.56,
        smoothness: 0.14,
        spill: 90.0,
        choke_px: 1.0,
        feather_px: 1.0,
        clip_black: 14.0,
        clip_white: 88.0,
        shadow_assist: 65.0,
        hair_detail: 30.0,
        spill_luma_restore: 75.0,
    },
    FxChromaKeyPreset {
        id: 3, // Fine Hair & Glasses
        key_color_argb: 0xFF18C824,
        screen_type: 0,
        similarity: 0.40,
        smoothness: 0.18,
        spill: 88.0,
        choke_px: -0.2,
        feather_px: 1.2,
        clip_black: 4.0,
        clip_white: 96.0,
        shadow_assist: 20.0,
        hair_detail: 80.0,
        spill_luma_restore: 85.0,
    },
    FxChromaKeyPreset {
        id: 4, // Studio Blue Screen
        key_color_argb: 0xFF1448D8,
        screen_type: 1,
        similarity: 0.44,
        smoothness: 0.12,
        spill: 82.0,
        choke_px: 0.6,
        feather_px: 0.8,
        clip_black: 8.0,
        clip_white: 94.0,
        shadow_assist: 35.0,
        hair_detail: 35.0,
        spill_luma_restore: 75.0,
    },
    FxChromaKeyPreset {
        id: 5, // Pure Digital Green (#00FF00)
        key_color_argb: 0xFF00FF00,
        screen_type: 0,
        similarity: 0.35,
        smoothness: 0.06,
        spill: 85.0,
        choke_px: 0.2,
        feather_px: 0.4,
        clip_black: 5.0,
        clip_white: 96.0,
        shadow_assist: 10.0,
        hair_detail: 25.0,
        spill_luma_restore: 70.0,
    },
    FxChromaKeyPreset {
        id: 6, // Magenta UI (#FF00FF)
        key_color_argb: 0xFFFF00FF,
        screen_type: 2,
        similarity: 0.38,
        smoothness: 0.08,
        spill: 75.0,
        choke_px: 0.3,
        feather_px: 0.5,
        clip_black: 5.0,
        clip_white: 95.0,
        shadow_assist: 15.0,
        hair_detail: 20.0,
        spill_luma_restore: 75.0,
    },
];

pub fn build_chroma_key_uniforms(inp: &FxChromaKeyInput) -> FxChromaKeyUniforms {
    let key_lin = [
        srgb_to_linear(inp.key_color_srgb[0]),
        srgb_to_linear(inp.key_color_srgb[1]),
        srgb_to_linear(inp.key_color_srgb[2]),
    ];

    // Zero-sum chroma vector relative to Rec.709 luminance guarantees neutral grays project to 0.
    let y_k = dot3(LUMA_W, key_lin);
    let c_k = [key_lin[0] - y_k, key_lin[1] - y_k, key_lin[2] - y_k];
    let s_key = len3(c_k);

    let (is_chromatic, u_key_xyz, u_orth_xyz, s_val) = if s_key > 1e-4 {
        let uk = [c_k[0] / s_key, c_k[1] / s_key, c_k[2] / s_key];
        // cross(LUMA_W, uk) is guaranteed perpendicular to both Rec.709 luma and uk.
        let uo = norm3(cross3(LUMA_W, uk));
        (1.0_f32, uk, uo, s_key)
    } else {
        // Achromatic fallback (user picked pure gray/black/white) — never produce NaN.
        (0.0_f32, [0.0, 0.0, 0.0], [0.0, 0.0, 0.0], 0.0_f32)
    };

    let similarity = inp.similarity.clamp(0.01, 1.0);
    let smoothness = inp.smoothness.clamp(0.005, 0.5);
    let center = 1.0 - similarity;
    let sim_low = (center - smoothness * 0.5).clamp(0.01, 0.99);
    let sim_high = (center + smoothness * 0.5).clamp(sim_low + 0.005, 1.25);

    let clip_black_01 = (inp.clip_black * 0.01).clamp(0.0, 0.95);
    let clip_white_01 = (inp.clip_white * 0.01).clamp(clip_black_01 + 0.01, 1.0);

    let tint_lin = [
        srgb_to_linear(inp.spill_tint_rgb[0]),
        srgb_to_linear(inp.spill_tint_rgb[1]),
        srgb_to_linear(inp.spill_tint_rgb[2]),
    ];

    FxChromaKeyUniforms {
        key_linear: [key_lin[0], key_lin[1], key_lin[2], is_chromatic],
        u_key: [u_key_xyz[0], u_key_xyz[1], u_key_xyz[2], s_val],
        u_orth: [u_orth_xyz[0], u_orth_xyz[1], u_orth_xyz[2], 0.0],
        sim_low,
        sim_high,
        clip_black_01,
        clip_white_01,
        shadow_assist_01: (inp.shadow_assist * 0.01).clamp(0.0, 1.0),
        hair_detail_01: (inp.hair_detail * 0.01).clamp(0.0, 1.0),
        choke_px: inp.choke_px.clamp(-6.0, 6.0),
        feather_px: inp.feather_px.clamp(0.0, 8.0),
        spill_01: (inp.spill * 0.01).clamp(0.0, 1.0),
        luma_restore_01: (inp.spill_luma_restore * 0.01).clamp(0.0, 1.0),
        spill_tint_lin: [
            tint_lin[0],
            tint_lin[1],
            tint_lin[2],
            (inp.spill_tint_strength * 0.01).clamp(0.0, 1.0),
        ],
        view_mode: inp.view_mode.clamp(0, 3),
    }
}

pub fn get_preset(id: u32) -> Option<FxChromaKeyPreset> {
    CHROMA_KEY_PRESETS.iter().copied().find(|p| p.id == id)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn default_input(key_srgb: [f32; 3]) -> FxChromaKeyInput {
        FxChromaKeyInput {
            key_color_srgb: key_srgb,
            similarity: 0.42,
            smoothness: 0.10,
            spill: 80.0,
            choke_px: 0.6,
            feather_px: 0.8,
            clip_black: 6.0,
            clip_white: 94.0,
            shadow_assist: 30.0,
            hair_detail: 35.0,
            spill_luma_restore: 75.0,
            spill_tint_rgb: [0.5, 0.5, 0.5],
            spill_tint_strength: 0.0,
            view_mode: 0,
        }
    }

    #[test]
    fn basis_is_orthonormal_and_luma_orthogonal() {
        let keys = [
            [
                0x18 as f32 / 255.0,
                0xC8 as f32 / 255.0,
                0x24 as f32 / 255.0,
            ],
            [
                0x14 as f32 / 255.0,
                0x48 as f32 / 255.0,
                0xD8 as f32 / 255.0,
            ],
            [1.0, 0.0, 1.0],
            [0.0, 1.0, 0.0],
        ];
        for k in keys {
            let u = build_chroma_key_uniforms(&default_input(k));
            assert_eq!(u.key_linear[3], 1.0);
            let uk = [u.u_key[0], u.u_key[1], u.u_key[2]];
            let uo = [u.u_orth[0], u.u_orth[1], u.u_orth[2]];
            assert!((len3(uk) - 1.0).abs() < 1e-5);
            assert!((len3(uo) - 1.0).abs() < 1e-5);
            assert!(dot3(uk, uo).abs() < 1e-5);
            assert!(dot3(LUMA_W, uk).abs() < 1e-5);
            assert!(dot3(LUMA_W, uo).abs() < 1e-5);
            assert!(u.u_key[3] > 0.05);
            assert!(u.sim_low < u.sim_high);
            assert!(u.clip_black_01 < u.clip_white_01);
        }
    }

    #[test]
    fn neutral_gray_has_zero_chroma_projection() {
        let u = build_chroma_key_uniforms(&default_input([0.094, 0.784, 0.141]));
        let uk = [u.u_key[0], u.u_key[1], u.u_key[2]];
        let uo = [u.u_orth[0], u.u_orth[1], u.u_orth[2]];
        for g in [0.0_f32, 0.15, 0.5, 0.85, 1.0] {
            let rgb = [g, g, g];
            let y = dot3(LUMA_W, rgb);
            let c = [rgb[0] - y, rgb[1] - y, rgb[2] - y];
            assert!(dot3(c, uk).abs() < 1e-6);
            assert!(dot3(c, uo).abs() < 1e-6);
        }
    }

    #[test]
    fn achromatic_key_falls_back_without_nan() {
        for gray in [[0.0, 0.0, 0.0], [0.5, 0.5, 0.5], [1.0, 1.0, 1.0]] {
            let u = build_chroma_key_uniforms(&default_input(gray));
            assert_eq!(u.key_linear[3], 0.0);
            assert_eq!(u.u_key[3], 0.0);
            assert!(u.sim_low.is_finite() && u.sim_high.is_finite());
        }
    }

    #[test]
    fn chroma_presets_valid() {
        assert_eq!(CHROMA_KEY_PRESETS.len(), 6);
        for id in 1..=6 {
            let p = get_preset(id).expect("preset must exist");
            assert!(p.similarity > 0.0 && p.similarity <= 1.0);
            assert!(p.smoothness > 0.0 && p.smoothness <= 0.5);
            assert!(p.clip_black < p.clip_white);
            assert!((0..=3).contains(&p.screen_type));
        }
        assert!(get_preset(99).is_none());
    }
}
