//! Analytical SDF shape mask presets.

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxShapeMaskPreset {
    pub id: u32,
    pub shape: i32, // 0=RoundedRect,1=CircleEllipse,2=Squircle,3=Polygon,4=Star,5=GradientWipe,6=DynamicSource,7=Heart,8=ImageFile
    pub center_x: f32,
    pub center_y: f32,
    pub width_pct: f32,
    pub height_pct: f32,
    pub lock_aspect: bool,
    pub rotation_deg: f32,
    pub corner_pct: f32,
    pub squircle_n: f32,
    pub sides: i32,
    pub star_inner: f32,
    pub feather_px: f32,
    pub angle_deg: f32,
    pub invert: bool,
    pub mask_action: i32, // 0=AlphaCutout, 1=Adjustment
    pub adj_brightness: f32,
    pub adj_contrast: f32,
    pub adj_saturation: f32,
    pub adj_hue_deg: f32,
}

pub const SHAPE_MASK_PRESETS: &[FxShapeMaskPreset] = &[
    FxShapeMaskPreset {
        id: 1, // Rounded Webcam Card
        shape: 0,
        center_x: 50.0,
        center_y: 50.0,
        width_pct: 100.0,
        height_pct: 100.0,
        lock_aspect: false,
        rotation_deg: 0.0,
        corner_pct: 14.0,
        squircle_n: 4.0,
        sides: 6,
        star_inner: 0.5,
        feather_px: 1.5,
        angle_deg: 0.0,
        invert: false,
        mask_action: 0,
        adj_brightness: 0.0,
        adj_contrast: 0.0,
        adj_saturation: 0.0,
        adj_hue_deg: 0.0,
    },
    FxShapeMaskPreset {
        id: 2, // Circle Avatar (1:1)
        shape: 1,
        center_x: 50.0,
        center_y: 50.0,
        width_pct: 92.0,
        height_pct: 92.0,
        lock_aspect: true,
        rotation_deg: 0.0,
        corner_pct: 0.0,
        squircle_n: 4.0,
        sides: 6,
        star_inner: 0.5,
        feather_px: 1.5,
        angle_deg: 0.0,
        invert: false,
        mask_action: 0,
        adj_brightness: 0.0,
        adj_contrast: 0.0,
        adj_saturation: 0.0,
        adj_hue_deg: 0.0,
    },
    FxShapeMaskPreset {
        id: 3, // Modern Squircle
        shape: 2,
        center_x: 50.0,
        center_y: 50.0,
        width_pct: 96.0,
        height_pct: 96.0,
        lock_aspect: false,
        rotation_deg: 0.0,
        corner_pct: 0.0,
        squircle_n: 4.2,
        sides: 6,
        star_inner: 0.5,
        feather_px: 1.5,
        angle_deg: 0.0,
        invert: false,
        mask_action: 0,
        adj_brightness: 0.0,
        adj_contrast: 0.0,
        adj_saturation: 0.0,
        adj_hue_deg: 0.0,
    },
    FxShapeMaskPreset {
        id: 4, // Hexagon Badge
        shape: 3,
        center_x: 50.0,
        center_y: 50.0,
        width_pct: 92.0,
        height_pct: 92.0,
        lock_aspect: true,
        rotation_deg: 0.0,
        corner_pct: 10.0,
        squircle_n: 4.0,
        sides: 6,
        star_inner: 0.5,
        feather_px: 1.5,
        angle_deg: 0.0,
        invert: false,
        mask_action: 0,
        adj_brightness: 0.0,
        adj_contrast: 0.0,
        adj_saturation: 0.0,
        adj_hue_deg: 0.0,
    },
    FxShapeMaskPreset {
        id: 5, // Cinema 2.35:1 Letterbox
        shape: 0,
        center_x: 50.0,
        center_y: 50.0,
        width_pct: 100.0,
        height_pct: 74.0,
        lock_aspect: false,
        rotation_deg: 0.0,
        corner_pct: 0.0,
        squircle_n: 4.0,
        sides: 6,
        star_inner: 0.5,
        feather_px: 1.0,
        angle_deg: 0.0,
        invert: false,
        mask_action: 0,
        adj_brightness: 0.0,
        adj_contrast: 0.0,
        adj_saturation: 0.0,
        adj_hue_deg: 0.0,
    },
    FxShapeMaskPreset {
        id: 6, // Bottom Edge Fade
        shape: 5,
        center_x: 50.0,
        center_y: 75.0,
        width_pct: 100.0,
        height_pct: 100.0,
        lock_aspect: false,
        rotation_deg: 0.0,
        corner_pct: 0.0,
        squircle_n: 4.0,
        sides: 6,
        star_inner: 0.5,
        feather_px: 140.0,
        angle_deg: 90.0,
        invert: false,
        mask_action: 0,
        adj_brightness: 0.0,
        adj_contrast: 0.0,
        adj_saturation: 0.0,
        adj_hue_deg: 0.0,
    },
    FxShapeMaskPreset {
        id: 7, // Soft Oval Vignette
        shape: 1,
        center_x: 50.0,
        center_y: 50.0,
        width_pct: 94.0,
        height_pct: 94.0,
        lock_aspect: false,
        rotation_deg: 0.0,
        corner_pct: 0.0,
        squircle_n: 4.0,
        sides: 6,
        star_inner: 0.5,
        feather_px: 110.0,
        angle_deg: 0.0,
        invert: false,
        mask_action: 0,
        adj_brightness: 0.0,
        adj_contrast: 0.0,
        adj_saturation: 0.0,
        adj_hue_deg: 0.0,
    },
    FxShapeMaskPreset {
        id: 8, // Heart Avatar
        shape: 7,
        center_x: 50.0,
        center_y: 50.0,
        width_pct: 88.0,
        height_pct: 88.0,
        lock_aspect: true,
        rotation_deg: 0.0,
        corner_pct: 0.0,
        squircle_n: 4.0,
        sides: 6,
        star_inner: 0.5,
        feather_px: 1.5,
        angle_deg: 0.0,
        invert: false,
        mask_action: 0,
        adj_brightness: 0.0,
        adj_contrast: 0.0,
        adj_saturation: 0.0,
        adj_hue_deg: 0.0,
    },
    FxShapeMaskPreset {
        id: 9, // Spotlight Dim (Adjustment)
        shape: 1,
        center_x: 50.0,
        center_y: 50.0,
        width_pct: 68.0,
        height_pct: 78.0,
        lock_aspect: false,
        rotation_deg: 0.0,
        corner_pct: 0.0,
        squircle_n: 4.0,
        sides: 6,
        star_inner: 0.5,
        feather_px: 90.0,
        angle_deg: 0.0,
        invert: true,
        mask_action: 1,
        adj_brightness: -55.0,
        adj_contrast: 10.0,
        adj_saturation: -40.0,
        adj_hue_deg: 0.0,
    },
];

pub fn get_preset(id: u32) -> Option<FxShapeMaskPreset> {
    SHAPE_MASK_PRESETS.iter().copied().find(|p| p.id == id)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn shape_presets_are_valid_and_unique() {
        assert_eq!(SHAPE_MASK_PRESETS.len(), 9);
        for (i, p) in SHAPE_MASK_PRESETS.iter().enumerate() {
            assert_eq!(p.id, (i + 1) as u32);
            assert!((0..=8).contains(&p.shape));
            assert!((0..=1).contains(&p.mask_action));
            assert!((3..=12).contains(&p.sides));
            assert!(p.feather_px >= 0.0);
            assert!(p.width_pct > 0.0 && p.height_pct > 0.0);
        }
    }
}
