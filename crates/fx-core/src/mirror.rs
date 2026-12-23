//! Source Mirror presets.

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxMirrorPreset {
    pub id: u32,
    pub clone_mode: i32, // 0=Specific Source/Scene, 1=Current Program Scene, 2=Previous Program Scene
    pub buffer_mode: i32, // 0=Direct (Zero-Copy), 1=Buffered Full (1x), 2=Buffered Half (1/2), 3=Buffered Quarter (1/4)
    pub flip_h: bool,
    pub flip_v: bool,
    pub reflection_enabled: bool,
    pub top_opacity: f32,
    pub fade_height: f32,
    pub fade_curve: f32,
    pub opacity: f32,
}

pub const MIRROR_PRESETS: &[FxMirrorPreset] = &[
    FxMirrorPreset {
        id: 1, // Clean Zero-Copy Clone
        clone_mode: 0,
        buffer_mode: 0,
        flip_h: false,
        flip_v: false,
        reflection_enabled: false,
        top_opacity: 100.0,
        fade_height: 100.0,
        fade_curve: 1.0,
        opacity: 100.0,
    },
    FxMirrorPreset {
        id: 2, // Soft Floor Reflection
        clone_mode: 0,
        buffer_mode: 0,
        flip_h: false,
        flip_v: true,
        reflection_enabled: true,
        top_opacity: 48.0,
        fade_height: 55.0,
        fade_curve: 1.8,
        opacity: 100.0,
    },
    FxMirrorPreset {
        id: 3, // Glossy Studio Reflection
        clone_mode: 0,
        buffer_mode: 0,
        flip_h: false,
        flip_v: true,
        reflection_enabled: true,
        top_opacity: 68.0,
        fade_height: 75.0,
        fade_curve: 1.3,
        opacity: 100.0,
    },
    FxMirrorPreset {
        id: 4, // Horizontal Mirror Flip
        clone_mode: 0,
        buffer_mode: 0,
        flip_h: true,
        flip_v: false,
        reflection_enabled: false,
        top_opacity: 100.0,
        fade_height: 100.0,
        fade_curve: 1.0,
        opacity: 100.0,
    },
    FxMirrorPreset {
        id: 5, // Live Scene Backdrop (Half-Res Buffered)
        clone_mode: 1,
        buffer_mode: 2,
        flip_h: false,
        flip_v: false,
        reflection_enabled: false,
        top_opacity: 100.0,
        fade_height: 100.0,
        fade_curve: 1.0,
        opacity: 100.0,
    },
];

pub fn get_preset(id: u32) -> Option<FxMirrorPreset> {
    MIRROR_PRESETS.iter().copied().find(|p| p.id == id)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mirror_presets_valid() {
        assert_eq!(MIRROR_PRESETS.len(), 5);
        assert!(get_preset(2).unwrap().reflection_enabled);
        let live = get_preset(5).unwrap();
        assert_eq!(live.clone_mode, 1);
        assert_eq!(live.buffer_mode, 2);
        assert!(get_preset(99).is_none());
    }
}
