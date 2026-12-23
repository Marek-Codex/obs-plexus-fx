//! Color grading uniform builder (white balance 3x3, EV, LGG, rolloff) and presets.

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxColorGradeInput {
    pub exposure_ev: f32,
    pub contrast: f32,
    pub highlights: f32,
    pub shadows: f32,
    pub temperature: f32,
    pub tint: f32,
    pub vibrance: f32,
    pub saturation: f32,
    pub vignette: f32,
    pub sharpen: f32,
    pub highlight_rolloff: f32,
    pub lift_rgb: [f32; 3],
    pub gamma_rgb: [f32; 3],
    pub gain_rgb: [f32; 3],
    pub split_shadow_rgb: [f32; 3],
    pub split_highlight_rgb: [f32; 3],
    pub split_strength: f32,
    pub skin_protect: bool,
    pub lut_active: bool,
    pub lut_strength: f32,
    pub mix: f32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct FxColorGradeUniforms {
    pub is_neutral: bool,
    pub exposure_gain: f32,
    pub contrast_amount: f32,
    pub highlights_amount: f32,
    pub shadows_amount: f32,
    pub wb_row0: [f32; 4],
    pub wb_row1: [f32; 4],
    pub wb_row2: [f32; 4],
    pub vibrance_amount: f32,
    pub saturation_gain: f32,
    pub vignette_amount: f32,
    pub sharpen_amount: f32,
    pub rolloff_amount: f32,
    pub lift: [f32; 4],
    pub inv_gamma: [f32; 4],
    pub gain: [f32; 4],
    pub split_shadow: [f32; 4],
    pub split_highlight: [f32; 4],
    pub split_strength: f32,
    pub skin_protect: f32,
    pub lut_strength: f32,
    pub mix_amount: f32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxColorGradePreset {
    pub id: u32,
    pub exposure_ev: f32,
    pub contrast: f32,
    pub highlights: f32,
    pub shadows: f32,
    pub temperature: f32,
    pub tint: f32,
    pub vibrance: f32,
    pub saturation: f32,
    pub vignette: f32,
    pub sharpen: f32,
    pub highlight_rolloff: f32,
    pub lift_rgb: [f32; 3],
    pub gamma_rgb: [f32; 3],
    pub gain_rgb: [f32; 3],
    pub split_shadow_argb: u32,
    pub split_highlight_argb: u32,
    pub split_strength: f32,
    pub skin_protect: bool,
}

pub fn build_white_balance_matrix(temperature: f32, tint: f32) -> [[f32; 3]; 3] {
    let t = (temperature / 100.0).clamp(-1.0, 1.0);
    let g = (tint / 100.0).clamp(-1.0, 1.0);

    // Warm shifts R up / B down; Tint + shifts magenta (G down, R/B slightly up).
    let r_scale = 1.0 + 0.18 * t + 0.04 * g;
    let g_scale = 1.0 - 0.14 * g;
    let b_scale = 1.0 - 0.18 * t + 0.04 * g;

    // Normalize using Rec.709 luma weights so neutral mid-gray retains exact brightness.
    let luma = 0.2126 * r_scale + 0.7152 * g_scale + 0.0722 * b_scale;
    let norm = if luma > 1e-4 { 1.0 / luma } else { 1.0 };

    [
        [r_scale * norm, 0.0, 0.0],
        [0.0, g_scale * norm, 0.0],
        [0.0, 0.0, b_scale * norm],
    ]
}

pub fn build_color_grade_uniforms(inp: &FxColorGradeInput) -> FxColorGradeUniforms {
    let mix = (inp.mix / 100.0).clamp(0.0, 1.0);
    let lut_strength = if inp.lut_active {
        (inp.lut_strength / 100.0).clamp(0.0, 1.0)
    } else {
        0.0
    };

    let lgg_neutral = inp.lift_rgb.iter().all(|v| v.abs() < 1e-4)
        && inp.gamma_rgb.iter().all(|v| (*v - 1.0).abs() < 1e-4)
        && inp.gain_rgb.iter().all(|v| (*v - 1.0).abs() < 1e-4);

    let is_neutral = mix <= 1e-4
        || (inp.exposure_ev.abs() < 1e-4
            && inp.contrast.abs() < 1e-4
            && inp.highlights.abs() < 1e-4
            && inp.shadows.abs() < 1e-4
            && inp.temperature.abs() < 1e-4
            && inp.tint.abs() < 1e-4
            && inp.vibrance.abs() < 1e-4
            && inp.saturation.abs() < 1e-4
            && inp.vignette.abs() < 1e-4
            && inp.sharpen.abs() < 1e-4
            && inp.highlight_rolloff.abs() < 1e-4
            && inp.split_strength.abs() < 1e-4
            && lgg_neutral
            && lut_strength <= 1e-4);

    let wb = build_white_balance_matrix(inp.temperature, inp.tint);
    let inv_gamma = [
        1.0 / inp.gamma_rgb[0].clamp(0.25, 4.0),
        1.0 / inp.gamma_rgb[1].clamp(0.25, 4.0),
        1.0 / inp.gamma_rgb[2].clamp(0.25, 4.0),
        1.0,
    ];

    FxColorGradeUniforms {
        is_neutral,
        exposure_gain: 2.0_f32.powf(inp.exposure_ev.clamp(-4.0, 4.0)),
        contrast_amount: (inp.contrast / 100.0).clamp(-1.0, 1.0),
        highlights_amount: (inp.highlights / 100.0).clamp(-1.0, 1.0),
        shadows_amount: (inp.shadows / 100.0).clamp(-1.0, 1.0),
        wb_row0: [wb[0][0], wb[0][1], wb[0][2], 0.0],
        wb_row1: [wb[1][0], wb[1][1], wb[1][2], 0.0],
        wb_row2: [wb[2][0], wb[2][1], wb[2][2], 0.0],
        vibrance_amount: (inp.vibrance / 100.0).clamp(-1.0, 1.0),
        saturation_gain: (1.0 + inp.saturation / 100.0).clamp(0.0, 2.0),
        vignette_amount: (inp.vignette / 100.0).clamp(-1.0, 1.0),
        sharpen_amount: (inp.sharpen / 100.0).clamp(0.0, 1.0),
        rolloff_amount: (inp.highlight_rolloff / 100.0).clamp(0.0, 1.0),
        lift: [
            inp.lift_rgb[0].clamp(-0.5, 0.5),
            inp.lift_rgb[1].clamp(-0.5, 0.5),
            inp.lift_rgb[2].clamp(-0.5, 0.5),
            0.0,
        ],
        inv_gamma,
        gain: [
            inp.gain_rgb[0].clamp(0.2, 2.5),
            inp.gain_rgb[1].clamp(0.2, 2.5),
            inp.gain_rgb[2].clamp(0.2, 2.5),
            1.0,
        ],
        split_shadow: [
            inp.split_shadow_rgb[0].clamp(0.0, 1.0),
            inp.split_shadow_rgb[1].clamp(0.0, 1.0),
            inp.split_shadow_rgb[2].clamp(0.0, 1.0),
            0.0,
        ],
        split_highlight: [
            inp.split_highlight_rgb[0].clamp(0.0, 1.0),
            inp.split_highlight_rgb[1].clamp(0.0, 1.0),
            inp.split_highlight_rgb[2].clamp(0.0, 1.0),
            0.0,
        ],
        split_strength: (inp.split_strength / 100.0).clamp(0.0, 1.0),
        skin_protect: if inp.skin_protect { 1.0 } else { 0.0 },
        lut_strength,
        mix_amount: mix,
    }
}

pub const COLOR_GRADE_PRESETS: &[FxColorGradePreset] = &[
    FxColorGradePreset {
        id: 1, // Clean Studio
        exposure_ev: 0.15,
        contrast: 8.0,
        highlights: -8.0,
        shadows: 10.0,
        temperature: -3.0,
        tint: 0.0,
        vibrance: 14.0,
        saturation: 0.0,
        vignette: 0.0,
        sharpen: 15.0,
        highlight_rolloff: 12.0,
        lift_rgb: [0.0, 0.0, 0.0],
        gamma_rgb: [1.0, 1.0, 1.0],
        gain_rgb: [1.0, 1.0, 1.0],
        split_shadow_argb: 0xFF808080,
        split_highlight_argb: 0xFF808080,
        split_strength: 0.0,
        skin_protect: true,
    },
    FxColorGradePreset {
        id: 2, // Warm Broadcast
        exposure_ev: 0.1,
        contrast: 10.0,
        highlights: -6.0,
        shadows: 6.0,
        temperature: 18.0,
        tint: 3.0,
        vibrance: 12.0,
        saturation: 4.0,
        vignette: -12.0,
        sharpen: 12.0,
        highlight_rolloff: 15.0,
        lift_rgb: [0.01, 0.0, -0.01],
        gamma_rgb: [1.0, 1.0, 1.0],
        gain_rgb: [1.02, 1.0, 0.96],
        split_shadow_argb: 0xFF808080,
        split_highlight_argb: 0xFFFFD8A8,
        split_strength: 0.0,
        skin_protect: true,
    },
    FxColorGradePreset {
        id: 3, // Plexus Cyberpunk
        exposure_ev: 0.0,
        contrast: 18.0,
        highlights: 5.0,
        shadows: -8.0,
        temperature: -22.0,
        tint: 14.0,
        vibrance: 24.0,
        saturation: 6.0,
        vignette: -22.0,
        sharpen: 16.0,
        highlight_rolloff: 10.0,
        lift_rgb: [-0.01, 0.0, 0.02],
        gamma_rgb: [1.0, 1.0, 1.0],
        gain_rgb: [0.96, 1.01, 1.06],
        split_shadow_argb: 0xFF163858,
        split_highlight_argb: 0xFF3CA0FF,
        split_strength: 28.0,
        skin_protect: false,
    },
    FxColorGradePreset {
        id: 4, // Filmic Cinema
        exposure_ev: 0.0,
        contrast: 16.0,
        highlights: -14.0,
        shadows: -4.0,
        temperature: 4.0,
        tint: -2.0,
        vibrance: 6.0,
        saturation: -10.0,
        vignette: -25.0,
        sharpen: 8.0,
        highlight_rolloff: 35.0,
        lift_rgb: [0.02, 0.025, 0.035],
        gamma_rgb: [1.0, 1.0, 1.0],
        gain_rgb: [1.02, 0.99, 0.94],
        split_shadow_argb: 0xFF3A5268,
        split_highlight_argb: 0xFFFFE2BA,
        split_strength: 18.0,
        skin_protect: true,
    },
    FxColorGradePreset {
        id: 5, // Punchy Gameplay
        exposure_ev: 0.05,
        contrast: 14.0,
        highlights: 0.0,
        shadows: 8.0,
        temperature: 0.0,
        tint: 0.0,
        vibrance: 26.0,
        saturation: 8.0,
        vignette: 0.0,
        sharpen: 22.0,
        highlight_rolloff: 15.0,
        lift_rgb: [0.0, 0.0, 0.0],
        gamma_rgb: [1.0, 1.0, 1.0],
        gain_rgb: [1.0, 1.0, 1.0],
        split_shadow_argb: 0xFF808080,
        split_highlight_argb: 0xFF808080,
        split_strength: 0.0,
        skin_protect: false,
    },
    FxColorGradePreset {
        id: 6, // Noir B&W
        exposure_ev: 0.05,
        contrast: 28.0,
        highlights: 8.0,
        shadows: -12.0,
        temperature: 0.0,
        tint: 0.0,
        vibrance: 0.0,
        saturation: -100.0,
        vignette: -30.0,
        sharpen: 18.0,
        highlight_rolloff: 18.0,
        lift_rgb: [0.01, 0.01, 0.01],
        gamma_rgb: [1.0, 1.0, 1.0],
        gain_rgb: [1.0, 1.0, 1.0],
        split_shadow_argb: 0xFF808080,
        split_highlight_argb: 0xFF808080,
        split_strength: 0.0,
        skin_protect: false,
    },
    FxColorGradePreset {
        id: 7, // Crisp Webcam Clarity
        exposure_ev: 0.08,
        contrast: 6.0,
        highlights: -5.0,
        shadows: 6.0,
        temperature: 0.0,
        tint: 0.0,
        vibrance: 8.0,
        saturation: 0.0,
        vignette: 0.0,
        sharpen: 38.0,
        highlight_rolloff: 10.0,
        lift_rgb: [0.0, 0.0, 0.0],
        gamma_rgb: [1.0, 1.0, 1.0],
        gain_rgb: [1.0, 1.0, 1.0],
        split_shadow_argb: 0xFF808080,
        split_highlight_argb: 0xFF808080,
        split_strength: 0.0,
        skin_protect: true,
    },
];

pub fn get_preset(id: u32) -> Option<FxColorGradePreset> {
    COLOR_GRADE_PRESETS.iter().copied().find(|p| p.id == id)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn neutral_input() -> FxColorGradeInput {
        FxColorGradeInput {
            exposure_ev: 0.0,
            contrast: 0.0,
            highlights: 0.0,
            shadows: 0.0,
            temperature: 0.0,
            tint: 0.0,
            vibrance: 0.0,
            saturation: 0.0,
            vignette: 0.0,
            sharpen: 0.0,
            highlight_rolloff: 0.0,
            lift_rgb: [0.0, 0.0, 0.0],
            gamma_rgb: [1.0, 1.0, 1.0],
            gain_rgb: [1.0, 1.0, 1.0],
            split_shadow_rgb: [0.5, 0.5, 0.5],
            split_highlight_rgb: [0.5, 0.5, 0.5],
            split_strength: 0.0,
            skin_protect: true,
            lut_active: false,
            lut_strength: 100.0,
            mix: 100.0,
        }
    }

    #[test]
    fn neutral_grade_is_identity_and_skipped() {
        let u = build_color_grade_uniforms(&neutral_input());
        assert!(u.is_neutral);
        assert!((u.exposure_gain - 1.0).abs() < 1e-6);
        assert!((u.wb_row0[0] - 1.0).abs() < 1e-6);
        assert!((u.wb_row1[1] - 1.0).abs() < 1e-6);
        assert!((u.wb_row2[2] - 1.0).abs() < 1e-6);
    }

    #[test]
    fn white_balance_preserves_rec709_luma() {
        for (t, g) in [(50.0, 0.0), (-80.0, 30.0), (100.0, -100.0)] {
            let m = build_white_balance_matrix(t, g);
            let luma = 0.2126 * m[0][0] + 0.7152 * m[1][1] + 0.0722 * m[2][2];
            assert!((luma - 1.0).abs() < 1e-5, "luma={luma} for t={t}, g={g}");
        }
    }

    #[test]
    fn exposure_and_lut_disable_neutral_flag() {
        let mut inp = neutral_input();
        inp.exposure_ev = 1.0;
        let u = build_color_grade_uniforms(&inp);
        assert!(!u.is_neutral);
        assert!((u.exposure_gain - 2.0).abs() < 1e-5);

        let mut lut_inp = neutral_input();
        lut_inp.lut_active = true;
        lut_inp.lut_strength = 50.0;
        assert!(!build_color_grade_uniforms(&lut_inp).is_neutral);

        lut_inp.mix = 0.0;
        assert!(build_color_grade_uniforms(&lut_inp).is_neutral);
    }
}
