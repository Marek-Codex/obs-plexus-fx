//! Uniform builder and preset catalog for Plexus Retro & Glitch.

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxRetroInput {
    pub crt_curvature: f32,     // 0..100
    pub crt_bezel: f32,         // 0..100
    pub scanlines: f32,         // 0..100
    pub phosphor_mask: i32,     // 0=Off, 1=ApertureGrille, 2=ShadowMask, 3=SlotMask
    pub phosphor_strength: f32, // 0..100
    pub halation: f32,          // 0..100
    pub vhs_wear: f32,          // 0..100
    pub vhs_head_tear: f32,     // 0..100
    pub vhs_chroma_bleed: f32,  // 0..12 px
    pub interlace: f32,         // 0..100
    pub glitch_amount: f32,     // 0..100
    pub chromatic_px: f32,      // 0..24 px
    pub bayer_dither: f32,      // 0..100
    pub posterize_levels: i32,  // 0=Off, 2..64
    pub palette_mode: i32, // 0=FullColor, 1=CustomDuotone, 2=PlexusCyberTerminal, 3=GameBoyDMG, 4=AmberCRT
    pub palette_dark_rgb: [f32; 3],
    pub palette_light_rgb: [f32; 3],
    pub fps_limit: i32, // 0=Off (Live), 1..60
    pub mix: f32,       // 0..100
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxRetroUniforms {
    pub is_neutral: bool,
    pub crt_curvature: f32, // 0..1
    pub crt_bezel: f32,     // 0..1
    pub scanlines: f32,     // 0..1
    pub phosphor_mask: i32,
    pub phosphor_strength: f32, // 0..1
    pub halation: f32,          // 0..1
    pub vhs_wear: f32,          // 0..1
    pub vhs_head_tear: f32,     // 0..1
    pub vhs_chroma_bleed: f32,  // px
    pub interlace: f32,         // 0..1
    pub glitch_amount: f32,     // 0..1
    pub chromatic_px: f32,      // px
    pub bayer_dither: f32,      // 0..1
    pub posterize_steps: f32,   // 0.0=Off, else 2..64
    pub palette_mode: i32,
    pub palette_dark: [f32; 4],
    pub palette_light: [f32; 4],
    pub mix_amount: f32, // 0..1
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxRetroPreset {
    pub id: u32,
    pub crt_curvature: f32,
    pub crt_bezel: f32,
    pub scanlines: f32,
    pub phosphor_mask: i32,
    pub phosphor_strength: f32,
    pub halation: f32,
    pub vhs_wear: f32,
    pub vhs_head_tear: f32,
    pub vhs_chroma_bleed: f32,
    pub interlace: f32,
    pub glitch_amount: f32,
    pub chromatic_px: f32,
    pub bayer_dither: f32,
    pub posterize_levels: i32,
    pub palette_mode: i32,
    pub palette_dark_argb: u32,
    pub palette_light_argb: u32,
    pub fps_limit: i32,
}

pub const RETRO_PRESETS: &[FxRetroPreset] = &[
    FxRetroPreset {
        id: 1, // Sony Trinitron CRT
        crt_curvature: 24.0,
        crt_bezel: 48.0,
        scanlines: 58.0,
        phosphor_mask: 1,
        phosphor_strength: 52.0,
        halation: 34.0,
        vhs_wear: 0.0,
        vhs_head_tear: 0.0,
        vhs_chroma_bleed: 0.6,
        interlace: 12.0,
        glitch_amount: 0.0,
        chromatic_px: 1.4,
        bayer_dither: 0.0,
        posterize_levels: 0,
        palette_mode: 0,
        palette_dark_argb: 0xFF07111C,
        palette_light_argb: 0xFF3CA0FF,
        fps_limit: 0,
    },
    FxRetroPreset {
        id: 2, // Worn 90s VHS Tape
        crt_curvature: 10.0,
        crt_bezel: 22.0,
        scanlines: 34.0,
        phosphor_mask: 0,
        phosphor_strength: 0.0,
        halation: 18.0,
        vhs_wear: 62.0,
        vhs_head_tear: 72.0,
        vhs_chroma_bleed: 4.5,
        interlace: 46.0,
        glitch_amount: 14.0,
        chromatic_px: 2.2,
        bayer_dither: 0.0,
        posterize_levels: 0,
        palette_mode: 0,
        palette_dark_argb: 0xFF07111C,
        palette_light_argb: 0xFF3CA0FF,
        fps_limit: 0,
    },
    FxRetroPreset {
        id: 3, // Plexus Cyberpunk Glitch
        crt_curvature: 14.0,
        crt_bezel: 30.0,
        scanlines: 44.0,
        phosphor_mask: 3,
        phosphor_strength: 38.0,
        halation: 28.0,
        vhs_wear: 24.0,
        vhs_head_tear: 18.0,
        vhs_chroma_bleed: 2.2,
        interlace: 18.0,
        glitch_amount: 58.0,
        chromatic_px: 4.8,
        bayer_dither: 16.0,
        posterize_levels: 0,
        palette_mode: 0,
        palette_dark_argb: 0xFF07111C,
        palette_light_argb: 0xFF3CA0FF,
        fps_limit: 0,
    },
    FxRetroPreset {
        id: 4, // 1-Bit Obra Dinn Bayer Dither
        crt_curvature: 0.0,
        crt_bezel: 0.0,
        scanlines: 0.0,
        phosphor_mask: 0,
        phosphor_strength: 0.0,
        halation: 0.0,
        vhs_wear: 0.0,
        vhs_head_tear: 0.0,
        vhs_chroma_bleed: 0.0,
        interlace: 0.0,
        glitch_amount: 0.0,
        chromatic_px: 0.0,
        bayer_dither: 92.0,
        posterize_levels: 2,
        palette_mode: 1,
        palette_dark_argb: 0xFF14181F,
        palette_light_argb: 0xFFF2EBDC,
        fps_limit: 0,
    },
    FxRetroPreset {
        id: 5, // #3CA0FF Phosphor Terminal
        crt_curvature: 22.0,
        crt_bezel: 46.0,
        scanlines: 62.0,
        phosphor_mask: 2,
        phosphor_strength: 45.0,
        halation: 40.0,
        vhs_wear: 16.0,
        vhs_head_tear: 0.0,
        vhs_chroma_bleed: 0.0,
        interlace: 15.0,
        glitch_amount: 10.0,
        chromatic_px: 1.5,
        bayer_dither: 42.0,
        posterize_levels: 6,
        palette_mode: 2,
        palette_dark_argb: 0xFF07111C,
        palette_light_argb: 0xFF3CA0FF,
        fps_limit: 0,
    },
    FxRetroPreset {
        id: 6, // Game Boy 4-Tone DMG
        crt_curvature: 6.0,
        crt_bezel: 18.0,
        scanlines: 28.0,
        phosphor_mask: 0,
        phosphor_strength: 0.0,
        halation: 0.0,
        vhs_wear: 0.0,
        vhs_head_tear: 0.0,
        vhs_chroma_bleed: 0.0,
        interlace: 0.0,
        glitch_amount: 0.0,
        chromatic_px: 0.0,
        bayer_dither: 55.0,
        posterize_levels: 4,
        palette_mode: 3,
        palette_dark_argb: 0xFF0F380F,
        palette_light_argb: 0xFF9BBC0F,
        fps_limit: 0,
    },
    FxRetroPreset {
        id: 7, // Analog Lens Chromatic
        crt_curvature: 16.0,
        crt_bezel: 26.0,
        scanlines: 0.0,
        phosphor_mask: 0,
        phosphor_strength: 0.0,
        halation: 22.0,
        vhs_wear: 12.0,
        vhs_head_tear: 0.0,
        vhs_chroma_bleed: 0.8,
        interlace: 0.0,
        glitch_amount: 0.0,
        chromatic_px: 6.5,
        bayer_dither: 0.0,
        posterize_levels: 0,
        palette_mode: 0,
        palette_dark_argb: 0xFF07111C,
        palette_light_argb: 0xFF3CA0FF,
        fps_limit: 0,
    },
    FxRetroPreset {
        id: 8, // 12 fps Stop-Motion
        crt_curvature: 0.0,
        crt_bezel: 12.0,
        scanlines: 0.0,
        phosphor_mask: 0,
        phosphor_strength: 0.0,
        halation: 0.0,
        vhs_wear: 14.0,
        vhs_head_tear: 0.0,
        vhs_chroma_bleed: 0.0,
        interlace: 0.0,
        glitch_amount: 0.0,
        chromatic_px: 0.0,
        bayer_dither: 0.0,
        posterize_levels: 0,
        palette_mode: 0,
        palette_dark_argb: 0xFF07111C,
        palette_light_argb: 0xFF3CA0FF,
        fps_limit: 12,
    },
];

pub fn get_preset(id: u32) -> Option<FxRetroPreset> {
    RETRO_PRESETS.iter().copied().find(|p| p.id == id)
}

pub fn build_retro_uniforms(input: &FxRetroInput) -> FxRetroUniforms {
    let crt_curvature = (input.crt_curvature * 0.01).clamp(0.0, 1.0);
    let crt_bezel = (input.crt_bezel * 0.01).clamp(0.0, 1.0);
    let scanlines = (input.scanlines * 0.01).clamp(0.0, 1.0);
    let phosphor_mask = input.phosphor_mask.clamp(0, 3);
    let phosphor_strength = (input.phosphor_strength * 0.01).clamp(0.0, 1.0);
    let halation = (input.halation * 0.01).clamp(0.0, 1.0);
    let vhs_wear = (input.vhs_wear * 0.01).clamp(0.0, 1.0);
    let vhs_head_tear = (input.vhs_head_tear * 0.01).clamp(0.0, 1.0);
    let vhs_chroma_bleed = input.vhs_chroma_bleed.clamp(0.0, 12.0);
    let interlace = (input.interlace * 0.01).clamp(0.0, 1.0);
    let glitch_amount = (input.glitch_amount * 0.01).clamp(0.0, 1.0);
    let chromatic_px = input.chromatic_px.clamp(0.0, 24.0);
    let bayer_dither = (input.bayer_dither * 0.01).clamp(0.0, 1.0);
    let posterize_steps = if input.posterize_levels >= 2 {
        input.posterize_levels.clamp(2, 64) as f32
    } else {
        0.0
    };
    let palette_mode = input.palette_mode.clamp(0, 4);
    let mix_amount = (input.mix * 0.01).clamp(0.0, 1.0);

    let (palette_dark, palette_light) = match palette_mode {
        2 => (
            // #07111C -> #3CA0FF
            [0.027_45, 0.066_67, 0.109_80, 1.0],
            [0.235_29, 0.627_45, 1.0, 1.0],
        ),
        4 => (
            // Amber CRT phosphor
            [0.070_59, 0.031_37, 0.0, 1.0],
            [1.0, 0.690_20, 0.125_49, 1.0],
        ),
        _ => (
            [
                input.palette_dark_rgb[0].clamp(0.0, 1.0),
                input.palette_dark_rgb[1].clamp(0.0, 1.0),
                input.palette_dark_rgb[2].clamp(0.0, 1.0),
                1.0,
            ],
            [
                input.palette_light_rgb[0].clamp(0.0, 1.0),
                input.palette_light_rgb[1].clamp(0.0, 1.0),
                input.palette_light_rgb[2].clamp(0.0, 1.0),
                1.0,
            ],
        ),
    };

    let all_zero = crt_curvature <= 0.001
        && crt_bezel <= 0.001
        && scanlines <= 0.001
        && (phosphor_mask == 0 || phosphor_strength <= 0.001)
        && halation <= 0.001
        && vhs_wear <= 0.001
        && vhs_head_tear <= 0.001
        && vhs_chroma_bleed <= 0.01
        && interlace <= 0.001
        && glitch_amount <= 0.001
        && chromatic_px <= 0.01
        && bayer_dither <= 0.001
        && posterize_steps < 2.0
        && palette_mode == 0;

    let is_neutral = mix_amount <= 0.001 || (input.fps_limit <= 0 && all_zero);

    FxRetroUniforms {
        is_neutral,
        crt_curvature,
        crt_bezel,
        scanlines,
        phosphor_mask,
        phosphor_strength,
        halation,
        vhs_wear,
        vhs_head_tear,
        vhs_chroma_bleed,
        interlace,
        glitch_amount,
        chromatic_px,
        bayer_dither,
        posterize_steps,
        palette_mode,
        palette_dark,
        palette_light,
        mix_amount,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn neutral_input() -> FxRetroInput {
        FxRetroInput {
            crt_curvature: 0.0,
            crt_bezel: 0.0,
            scanlines: 0.0,
            phosphor_mask: 0,
            phosphor_strength: 0.0,
            halation: 0.0,
            vhs_wear: 0.0,
            vhs_head_tear: 0.0,
            vhs_chroma_bleed: 0.0,
            interlace: 0.0,
            glitch_amount: 0.0,
            chromatic_px: 0.0,
            bayer_dither: 0.0,
            posterize_levels: 0,
            palette_mode: 0,
            palette_dark_rgb: [0.0, 0.0, 0.0],
            palette_light_rgb: [1.0, 1.0, 1.0],
            fps_limit: 0,
            mix: 100.0,
        }
    }

    #[test]
    fn neutral_retro_bypasses_and_fps_limit_prevents_bypass() {
        let mut inp = neutral_input();
        assert!(build_retro_uniforms(&inp).is_neutral);
        inp.fps_limit = 12;
        assert!(!build_retro_uniforms(&inp).is_neutral);
    }

    #[test]
    fn plexus_terminal_palette_resolves_cyan() {
        let mut inp = neutral_input();
        inp.palette_mode = 2;
        let u = build_retro_uniforms(&inp);
        assert!(!u.is_neutral);
        assert!((u.palette_light[0] - 0x3C as f32 / 255.0).abs() < 0.01);
        assert!((u.palette_light[1] - 0xA0 as f32 / 255.0).abs() < 0.01);
        assert!((u.palette_light[2] - 1.0).abs() < 0.01);
    }

    #[test]
    fn retro_presets_are_valid_and_unique() {
        assert_eq!(RETRO_PRESETS.len(), 8);
        for (i, p) in RETRO_PRESETS.iter().enumerate() {
            assert_eq!(p.id, (i + 1) as u32);
            assert!((0..=3).contains(&p.phosphor_mask));
            assert!((0..=4).contains(&p.palette_mode));
            assert!((0..=60).contains(&p.fps_limit));
            assert!(p.posterize_levels == 0 || (2..=64).contains(&p.posterize_levels));
        }
    }
}
