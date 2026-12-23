//! 1+JFA Signed Distance Field planner and auto canvas-padding calculator.

pub const FX_MAX_JFA_STEPS: usize = 12;

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxSdfInput {
    pub base_width: u32,
    pub base_height: u32,
    pub expand_bounds: bool,
    pub half_res: bool,
    pub outline_enabled: bool,
    pub outline_align: i32, // 0=Outside, 1=Center, 2=Inside
    pub outline_width: f32,
    pub outer_glow_enabled: bool,
    pub outer_glow_radius: f32,
    pub inner_glow_enabled: bool,
    pub inner_glow_radius: f32,
    pub shadow_enabled: bool,
    pub shadow_offset_x: f32,
    pub shadow_offset_y: f32,
    pub shadow_blur: f32,
    pub shadow_spread: f32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct FxSdfPlan {
    pub active: bool,
    pub pad_x: u32,
    pub pad_y: u32,
    pub out_width: u32,
    pub out_height: u32,
    pub jfa_width: u32,
    pub jfa_height: u32,
    pub jfa_scale: f32,
    pub step_count: i32,
    pub steps: [f32; FX_MAX_JFA_STEPS],
    pub max_outside_px: f32,
    pub max_inside_px: f32,
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxSdfPreset {
    pub id: u32,
    pub outline_enabled: bool,
    pub outline_align: i32,
    pub outline_width: f32,
    pub outline_color1_argb: u32,
    pub outline_color2_argb: u32,
    pub outline_gradient: bool,
    pub outline_grad_angle: f32,
    pub outline_opacity: f32,
    pub outer_glow_enabled: bool,
    pub outer_glow_color_argb: u32,
    pub outer_glow_radius: f32,
    pub outer_glow_intensity: f32,
    pub inner_glow_enabled: bool,
    pub inner_glow_color_argb: u32,
    pub inner_glow_radius: f32,
    pub inner_glow_intensity: f32,
    pub shadow_enabled: bool,
    pub shadow_color_argb: u32,
    pub shadow_offset_x: f32,
    pub shadow_offset_y: f32,
    pub shadow_blur: f32,
    pub shadow_spread: f32,
    pub shadow_opacity: f32,
    pub expand_bounds: bool,
}

pub fn plan_sdf(inp: &FxSdfInput) -> FxSdfPlan {
    let bw = inp.base_width.max(1);
    let bh = inp.base_height.max(1);

    let outline_active = inp.outline_enabled && inp.outline_width > 0.01;
    let glow_active = inp.outer_glow_enabled && inp.outer_glow_radius > 0.01;
    let inner_active = inp.inner_glow_enabled && inp.inner_glow_radius > 0.01;
    let shadow_active = inp.shadow_enabled;

    let mut plan = FxSdfPlan {
        active: outline_active || glow_active || inner_active || shadow_active,
        out_width: bw,
        out_height: bh,
        jfa_width: bw,
        jfa_height: bh,
        jfa_scale: 1.0,
        ..Default::default()
    };
    if !plan.active {
        return plan;
    }

    let (outline_out, outline_in) = if outline_active {
        let w = inp.outline_width.clamp(0.0, 64.0);
        match inp.outline_align {
            1 => (w * 0.5, w * 0.5),
            2 => (0.0, w),
            _ => (w, 0.0),
        }
    } else {
        (0.0, 0.0)
    };

    let glow_out = if glow_active {
        inp.outer_glow_radius.clamp(0.0, 180.0)
    } else {
        0.0
    };
    let glow_in = if inner_active {
        inp.inner_glow_radius.clamp(0.0, 180.0)
    } else {
        0.0
    };

    let (shadow_extent, shadow_pad_x, shadow_pad_y) = if shadow_active {
        let blur = inp.shadow_blur.clamp(0.0, 180.0);
        let spread = inp.shadow_spread.clamp(-64.0, 64.0);
        let ext = (blur + spread.max(0.0)).max(0.0);
        let px = ext + inp.shadow_offset_x.abs().clamp(0.0, 200.0);
        let py = ext + inp.shadow_offset_y.abs().clamp(0.0, 200.0);
        (ext, px, py)
    } else {
        (0.0, 0.0, 0.0)
    };

    let max_out = outline_out.max(glow_out).max(shadow_extent) + 4.0;
    let max_in = outline_in.max(glow_in) + 4.0;
    plan.max_outside_px = max_out;
    plan.max_inside_px = max_in;

    if inp.expand_bounds {
        let need_x = outline_out.max(glow_out).max(shadow_pad_x);
        let need_y = outline_out.max(glow_out).max(shadow_pad_y);
        plan.pad_x = (need_x + 4.0).ceil().clamp(0.0, 256.0) as u32;
        plan.pad_y = (need_y + 4.0).ceil().clamp(0.0, 256.0) as u32;
    }

    plan.out_width = bw + 2 * plan.pad_x;
    plan.out_height = bh + 2 * plan.pad_y;

    let div = if inp.half_res { 2.0_f32 } else { 1.0_f32 };
    plan.jfa_scale = 1.0 / div;
    plan.jfa_width = ((plan.out_width as f32) / div).ceil().max(1.0) as u32;
    plan.jfa_height = ((plan.out_height as f32) / div).ceil().max(1.0) as u32;

    // 1+JFA step schedule in JFA-grid pixels covering max(max_out, max_in) * jfa_scale.
    let search_jfa = (max_out.max(max_in) * plan.jfa_scale).ceil().max(1.0);
    let mut max_step = 1u32;
    while (max_step as f32) * 2.0 <= search_jfa && max_step < 512 {
        max_step *= 2;
    }

    let mut count = 0usize;
    // Leading 1-px pass stabilizes sub-pixel contours dramatically.
    plan.steps[count] = 1.0;
    count += 1;

    let mut s = max_step;
    while s >= 1 && count < FX_MAX_JFA_STEPS {
        plan.steps[count] = s as f32;
        count += 1;
        if s == 1 {
            break;
        }
        s /= 2;
    }
    plan.step_count = count as i32;
    plan
}

pub const SDF_PRESETS: &[FxSdfPreset] = &[
    FxSdfPreset {
        id: 1, // Clean White Card Border
        outline_enabled: true,
        outline_align: 0,
        outline_width: 4.0,
        outline_color1_argb: 0xFFFFFFFF,
        outline_color2_argb: 0xFFD6EAFF,
        outline_gradient: false,
        outline_grad_angle: 45.0,
        outline_opacity: 100.0,
        outer_glow_enabled: false,
        outer_glow_color_argb: 0xFF3CA0FF,
        outer_glow_radius: 18.0,
        outer_glow_intensity: 0.0,
        inner_glow_enabled: false,
        inner_glow_color_argb: 0xFFFFFFFF,
        inner_glow_radius: 8.0,
        inner_glow_intensity: 0.0,
        shadow_enabled: true,
        shadow_color_argb: 0xFF000000,
        shadow_offset_x: 0.0,
        shadow_offset_y: 8.0,
        shadow_blur: 22.0,
        shadow_spread: 0.0,
        shadow_opacity: 52.0,
        expand_bounds: true,
    },
    FxSdfPreset {
        id: 2, // Plexus Cyan Glow
        outline_enabled: true,
        outline_align: 0,
        outline_width: 2.5,
        outline_color1_argb: 0xFF3CA0FF,
        outline_color2_argb: 0xFF7AC4FF,
        outline_gradient: false,
        outline_grad_angle: 45.0,
        outline_opacity: 100.0,
        outer_glow_enabled: true,
        outer_glow_color_argb: 0xFF3CA0FF,
        outer_glow_radius: 28.0,
        outer_glow_intensity: 85.0,
        inner_glow_enabled: true,
        inner_glow_color_argb: 0xFF3CA0FF,
        inner_glow_radius: 10.0,
        inner_glow_intensity: 35.0,
        shadow_enabled: false,
        shadow_color_argb: 0xFF000000,
        shadow_offset_x: 0.0,
        shadow_offset_y: 8.0,
        shadow_blur: 20.0,
        shadow_spread: 0.0,
        shadow_opacity: 50.0,
        expand_bounds: true,
    },
    FxSdfPreset {
        id: 3, // Soft Studio Drop Shadow
        outline_enabled: false,
        outline_align: 0,
        outline_width: 0.0,
        outline_color1_argb: 0xFFFFFFFF,
        outline_color2_argb: 0xFFFFFFFF,
        outline_gradient: false,
        outline_grad_angle: 0.0,
        outline_opacity: 100.0,
        outer_glow_enabled: false,
        outer_glow_color_argb: 0xFF3CA0FF,
        outer_glow_radius: 0.0,
        outer_glow_intensity: 0.0,
        inner_glow_enabled: false,
        inner_glow_color_argb: 0xFFFFFFFF,
        inner_glow_radius: 0.0,
        inner_glow_intensity: 0.0,
        shadow_enabled: true,
        shadow_color_argb: 0xFF000000,
        shadow_offset_x: 0.0,
        shadow_offset_y: 10.0,
        shadow_blur: 28.0,
        shadow_spread: 0.0,
        shadow_opacity: 65.0,
        expand_bounds: true,
    },
    FxSdfPreset {
        id: 4, // VTuber Sticker Outline
        outline_enabled: true,
        outline_align: 0,
        outline_width: 8.0,
        outline_color1_argb: 0xFFFFFFFF,
        outline_color2_argb: 0xFFFFFFFF,
        outline_gradient: false,
        outline_grad_angle: 0.0,
        outline_opacity: 100.0,
        outer_glow_enabled: false,
        outer_glow_color_argb: 0xFFFFFFFF,
        outer_glow_radius: 0.0,
        outer_glow_intensity: 0.0,
        inner_glow_enabled: false,
        inner_glow_color_argb: 0xFFFFFFFF,
        inner_glow_radius: 0.0,
        inner_glow_intensity: 0.0,
        shadow_enabled: true,
        shadow_color_argb: 0xFF000000,
        shadow_offset_x: 4.0,
        shadow_offset_y: 8.0,
        shadow_blur: 16.0,
        shadow_spread: 0.0,
        shadow_opacity: 55.0,
        expand_bounds: true,
    },
    FxSdfPreset {
        id: 5, // Cyber Dual-Tone Neon
        outline_enabled: true,
        outline_align: 0,
        outline_width: 4.0,
        outline_color1_argb: 0xFF3CA0FF,
        outline_color2_argb: 0xFFA03CFF,
        outline_gradient: true,
        outline_grad_angle: 45.0,
        outline_opacity: 100.0,
        outer_glow_enabled: true,
        outer_glow_color_argb: 0xFF3CA0FF,
        outer_glow_radius: 34.0,
        outer_glow_intensity: 95.0,
        inner_glow_enabled: false,
        inner_glow_color_argb: 0xFFA03CFF,
        inner_glow_radius: 8.0,
        inner_glow_intensity: 0.0,
        shadow_enabled: false,
        shadow_color_argb: 0xFF000000,
        shadow_offset_x: 0.0,
        shadow_offset_y: 8.0,
        shadow_blur: 20.0,
        shadow_spread: 0.0,
        shadow_opacity: 45.0,
        expand_bounds: true,
    },
    FxSdfPreset {
        id: 6, // Inner Rim Highlight
        outline_enabled: true,
        outline_align: 2,
        outline_width: 1.5,
        outline_color1_argb: 0xFF8CC8FF,
        outline_color2_argb: 0xFFFFFFFF,
        outline_gradient: false,
        outline_grad_angle: 0.0,
        outline_opacity: 90.0,
        outer_glow_enabled: false,
        outer_glow_color_argb: 0xFF3CA0FF,
        outer_glow_radius: 0.0,
        outer_glow_intensity: 0.0,
        inner_glow_enabled: true,
        inner_glow_color_argb: 0xFF3CA0FF,
        inner_glow_radius: 18.0,
        inner_glow_intensity: 45.0,
        shadow_enabled: false,
        shadow_color_argb: 0xFF000000,
        shadow_offset_x: 0.0,
        shadow_offset_y: 0.0,
        shadow_blur: 0.0,
        shadow_spread: 0.0,
        shadow_opacity: 0.0,
        expand_bounds: false,
    },
];

pub fn get_preset(id: u32) -> Option<FxSdfPreset> {
    SDF_PRESETS.iter().copied().find(|p| p.id == id)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn empty_input() -> FxSdfInput {
        FxSdfInput {
            base_width: 1280,
            base_height: 720,
            expand_bounds: true,
            half_res: false,
            outline_enabled: false,
            outline_align: 0,
            outline_width: 0.0,
            outer_glow_enabled: false,
            outer_glow_radius: 0.0,
            inner_glow_enabled: false,
            inner_glow_radius: 0.0,
            shadow_enabled: false,
            shadow_offset_x: 0.0,
            shadow_offset_y: 0.0,
            shadow_blur: 0.0,
            shadow_spread: 0.0,
        }
    }

    #[test]
    fn inactive_returns_zero_padding() {
        let p = plan_sdf(&empty_input());
        assert!(!p.active);
        assert_eq!(p.pad_x, 0);
        assert_eq!(p.pad_y, 0);
        assert_eq!(p.step_count, 0);
    }

    #[test]
    fn shadow_offset_expands_canvas_without_inflating_jfa_radius() {
        let mut inp = empty_input();
        inp.shadow_enabled = true;
        inp.shadow_offset_x = 40.0;
        inp.shadow_offset_y = 60.0;
        inp.shadow_blur = 20.0;
        let p = plan_sdf(&inp);
        assert!(p.active);
        assert_eq!(p.pad_x, 64);
        assert_eq!(p.pad_y, 84);
        assert!(p.max_outside_px < 30.0);
        assert!(p.step_count >= 2 && p.step_count <= FX_MAX_JFA_STEPS as i32);
        assert_eq!(p.steps[0], 1.0);
        assert_eq!(p.steps[(p.step_count - 1) as usize], 1.0);
    }

    #[test]
    fn half_res_reduces_jfa_grid_and_steps() {
        let mut inp = empty_input();
        inp.outer_glow_enabled = true;
        inp.outer_glow_radius = 64.0;
        let full = plan_sdf(&inp);
        inp.half_res = true;
        let half = plan_sdf(&inp);
        assert_eq!(half.jfa_width, half.out_width.div_ceil(2));
        assert!(half.step_count <= full.step_count);
    }

    #[test]
    fn expand_bounds_off_keeps_base_dimensions() {
        let mut inp = empty_input();
        inp.expand_bounds = false;
        inp.outline_enabled = true;
        inp.outline_width = 16.0;
        let p = plan_sdf(&inp);
        assert_eq!(p.pad_x, 0);
        assert_eq!(p.out_width, 1280);
        assert_eq!(p.out_height, 720);
    }
}
