#![allow(clippy::missing_safety_doc)]

use std::ffi::CStr;
use std::os::raw::c_char;
use std::path::Path;

use fx_core::chroma_key::{
    build_chroma_key_uniforms, get_preset as get_chroma_preset, FxChromaKeyInput,
    FxChromaKeyPreset, FxChromaKeyUniforms, CHROMA_KEY_PRESETS,
};
use fx_core::color_grade::{
    build_color_grade_uniforms, get_preset as get_grade_preset, FxColorGradeInput,
    FxColorGradePreset, FxColorGradeUniforms, COLOR_GRADE_PRESETS,
};
use fx_core::custom_shader::{
    prepare_custom_shader, FxShaderParam, PreparedShader, BUILTIN_SHADERS,
};
use fx_core::lut::{load_cube_lut_file, LutData};
use fx_core::mirror::{get_preset as get_mirror_preset, FxMirrorPreset, MIRROR_PRESETS};
use fx_core::retro::{
    build_retro_uniforms, get_preset as get_retro_preset, FxRetroInput, FxRetroPreset,
    FxRetroUniforms, RETRO_PRESETS,
};
use fx_core::sdf::{
    get_preset as get_sdf_preset, plan_sdf, FxSdfInput, FxSdfPlan, FxSdfPreset, SDF_PRESETS,
};
use fx_core::shape_mask::{get_preset as get_shape_preset, FxShapeMaskPreset, SHAPE_MASK_PRESETS};
use fx_core::transform3d::{
    get_preset as get_t3d_preset, solve_transform3d, FxTransform3DInput, FxTransform3DPlan,
    FxTransform3DPreset, TRANSFORM3D_PRESETS,
};

#[no_mangle]
pub unsafe extern "C" fn fx_solve_transform3d(
    input: *const FxTransform3DInput,
    out: *mut FxTransform3DPlan,
) -> bool {
    if input.is_null() || out.is_null() {
        return false;
    }
    *out = solve_transform3d(&*input);
    true
}

#[no_mangle]
pub extern "C" fn fx_transform3d_preset_count() -> u32 {
    TRANSFORM3D_PRESETS.len() as u32
}

#[no_mangle]
pub unsafe extern "C" fn fx_transform3d_get_preset(id: u32, out: *mut FxTransform3DPreset) -> bool {
    if out.is_null() {
        return false;
    }
    match get_t3d_preset(id) {
        Some(p) => {
            *out = p;
            true
        }
        None => false,
    }
}

#[no_mangle]
pub extern "C" fn fx_shape_mask_preset_count() -> u32 {
    SHAPE_MASK_PRESETS.len() as u32
}

#[no_mangle]
pub unsafe extern "C" fn fx_shape_mask_get_preset(id: u32, out: *mut FxShapeMaskPreset) -> bool {
    if out.is_null() {
        return false;
    }
    match get_shape_preset(id) {
        Some(p) => {
            *out = p;
            true
        }
        None => false,
    }
}

#[no_mangle]
pub unsafe extern "C" fn fx_plan_sdf(input: *const FxSdfInput, out: *mut FxSdfPlan) -> bool {
    if input.is_null() || out.is_null() {
        return false;
    }
    *out = plan_sdf(&*input);
    true
}

#[no_mangle]
pub extern "C" fn fx_sdf_preset_count() -> u32 {
    SDF_PRESETS.len() as u32
}

#[no_mangle]
pub unsafe extern "C" fn fx_sdf_get_preset(id: u32, out: *mut FxSdfPreset) -> bool {
    if out.is_null() {
        return false;
    }
    match get_sdf_preset(id) {
        Some(p) => {
            *out = p;
            true
        }
        None => false,
    }
}

#[no_mangle]
pub unsafe extern "C" fn fx_build_color_grade_uniforms(
    input: *const FxColorGradeInput,
    out: *mut FxColorGradeUniforms,
) -> bool {
    if input.is_null() || out.is_null() {
        return false;
    }
    *out = build_color_grade_uniforms(&*input);
    true
}

#[no_mangle]
pub extern "C" fn fx_color_grade_preset_count() -> u32 {
    COLOR_GRADE_PRESETS.len() as u32
}

#[no_mangle]
pub unsafe extern "C" fn fx_color_grade_get_preset(id: u32, out: *mut FxColorGradePreset) -> bool {
    if out.is_null() {
        return false;
    }
    match get_grade_preset(id) {
        Some(p) => {
            *out = p;
            true
        }
        None => false,
    }
}

pub struct FxLutBuffer(LutData);

#[no_mangle]
pub unsafe extern "C" fn fx_lut_load(path_utf8: *const c_char) -> *mut FxLutBuffer {
    if path_utf8.is_null() {
        return std::ptr::null_mut();
    }
    let Ok(s) = CStr::from_ptr(path_utf8).to_str() else {
        return std::ptr::null_mut();
    };
    if s.is_empty() {
        return std::ptr::null_mut();
    }
    match load_cube_lut_file(Path::new(s)) {
        Ok(data) => Box::into_raw(Box::new(FxLutBuffer(data))),
        Err(_) => std::ptr::null_mut(),
    }
}

#[no_mangle]
pub unsafe extern "C" fn fx_lut_width(lut: *const FxLutBuffer) -> u32 {
    lut.as_ref().map(|b| b.0.width).unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn fx_lut_height(lut: *const FxLutBuffer) -> u32 {
    lut.as_ref().map(|b| b.0.height).unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn fx_lut_size(lut: *const FxLutBuffer) -> u32 {
    lut.as_ref().map(|b| b.0.lut_size).unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn fx_lut_domain_min(lut: *const FxLutBuffer) -> *const f32 {
    lut.as_ref()
        .map(|b| b.0.domain_min.as_ptr())
        .unwrap_or(std::ptr::null())
}

#[no_mangle]
pub unsafe extern "C" fn fx_lut_domain_max(lut: *const FxLutBuffer) -> *const f32 {
    lut.as_ref()
        .map(|b| b.0.domain_max.as_ptr())
        .unwrap_or(std::ptr::null())
}

#[no_mangle]
pub unsafe extern "C" fn fx_lut_pixels_ptr(lut: *const FxLutBuffer) -> *const f32 {
    lut.as_ref()
        .map(|b| b.0.pixels.as_ptr())
        .unwrap_or(std::ptr::null())
}

#[no_mangle]
pub unsafe extern "C" fn fx_lut_free(lut: *mut FxLutBuffer) {
    if !lut.is_null() {
        drop(Box::from_raw(lut));
    }
}

#[no_mangle]
pub extern "C" fn fx_mirror_preset_count() -> u32 {
    MIRROR_PRESETS.len() as u32
}

#[no_mangle]
pub unsafe extern "C" fn fx_mirror_get_preset(id: u32, out: *mut FxMirrorPreset) -> bool {
    if out.is_null() {
        return false;
    }
    match get_mirror_preset(id) {
        Some(p) => {
            *out = p;
            true
        }
        None => false,
    }
}

#[no_mangle]
pub unsafe extern "C" fn fx_build_chroma_key_uniforms(
    input: *const FxChromaKeyInput,
    out: *mut FxChromaKeyUniforms,
) -> bool {
    if input.is_null() || out.is_null() {
        return false;
    }
    *out = build_chroma_key_uniforms(&*input);
    true
}

#[no_mangle]
pub extern "C" fn fx_chroma_key_preset_count() -> u32 {
    CHROMA_KEY_PRESETS.len() as u32
}

#[no_mangle]
pub unsafe extern "C" fn fx_chroma_key_get_preset(id: u32, out: *mut FxChromaKeyPreset) -> bool {
    if out.is_null() {
        return false;
    }
    match get_chroma_preset(id) {
        Some(p) => {
            *out = p;
            true
        }
        None => false,
    }
}

/* -------------------- Retro & Glitch -------------------- */

#[no_mangle]
pub unsafe extern "C" fn fx_build_retro_uniforms(
    input: *const FxRetroInput,
    out: *mut FxRetroUniforms,
) -> bool {
    if input.is_null() || out.is_null() {
        return false;
    }
    *out = build_retro_uniforms(&*input);
    true
}

#[no_mangle]
pub extern "C" fn fx_retro_preset_count() -> u32 {
    RETRO_PRESETS.len() as u32
}

#[no_mangle]
pub unsafe extern "C" fn fx_retro_get_preset(id: u32, out: *mut FxRetroPreset) -> bool {
    if out.is_null() {
        return false;
    }
    match get_retro_preset(id) {
        Some(p) => {
            *out = p;
            true
        }
        None => false,
    }
}

/* -------------------- Custom Shader -------------------- */

pub struct FxPreparedShader {
    hlsl_cstr: std::ffi::CString,
    inner: PreparedShader,
}

#[no_mangle]
pub extern "C" fn fx_custom_shader_builtin_count() -> u32 {
    BUILTIN_SHADERS.len() as u32
}

#[no_mangle]
pub extern "C" fn fx_custom_shader_builtin_name(id: u32) -> *const c_char {
    // Store static NUL-terminated names lazily without leaking per call.
    static NAMES: std::sync::OnceLock<Vec<std::ffi::CString>> = std::sync::OnceLock::new();
    let list = NAMES.get_or_init(|| {
        BUILTIN_SHADERS
            .iter()
            .map(|b| std::ffi::CString::new(b.name).unwrap_or_default())
            .collect()
    });
    list.get(id as usize)
        .map(|s| s.as_ptr())
        .unwrap_or(std::ptr::null())
}

#[no_mangle]
pub extern "C" fn fx_custom_shader_builtin_source(id: u32) -> *const c_char {
    static SOURCES: std::sync::OnceLock<Vec<std::ffi::CString>> = std::sync::OnceLock::new();
    let list = SOURCES.get_or_init(|| {
        BUILTIN_SHADERS
            .iter()
            .map(|b| std::ffi::CString::new(b.source).unwrap_or_default())
            .collect()
    });
    list.get(id as usize)
        .map(|s| s.as_ptr())
        .unwrap_or(std::ptr::null())
}

#[no_mangle]
pub unsafe extern "C" fn fx_shader_prepare(source_utf8: *const c_char) -> *mut FxPreparedShader {
    if source_utf8.is_null() {
        return std::ptr::null_mut();
    }
    let Ok(s) = CStr::from_ptr(source_utf8).to_str() else {
        return std::ptr::null_mut();
    };
    let inner = prepare_custom_shader(s);
    let hlsl_sanitized = inner.hlsl.replace('\0', "");
    let Ok(hlsl_cstr) = std::ffi::CString::new(hlsl_sanitized) else {
        return std::ptr::null_mut();
    };
    Box::into_raw(Box::new(FxPreparedShader { hlsl_cstr, inner }))
}

#[no_mangle]
pub unsafe extern "C" fn fx_shader_hlsl_ptr(s: *const FxPreparedShader) -> *const c_char {
    s.as_ref()
        .map(|b| b.hlsl_cstr.as_ptr())
        .unwrap_or(std::ptr::null())
}

#[no_mangle]
pub unsafe extern "C" fn fx_shader_is_full_effect(s: *const FxPreparedShader) -> bool {
    s.as_ref().map(|b| b.inner.is_full_effect).unwrap_or(false)
}

#[no_mangle]
pub unsafe extern "C" fn fx_shader_param_count(s: *const FxPreparedShader) -> u32 {
    s.as_ref().map(|b| b.inner.params.len() as u32).unwrap_or(0)
}

#[no_mangle]
pub unsafe extern "C" fn fx_shader_get_param(
    s: *const FxPreparedShader,
    index: u32,
    out: *mut FxShaderParam,
) -> bool {
    if out.is_null() {
        return false;
    }
    let Some(b) = s.as_ref() else {
        return false;
    };
    match b.inner.params.get(index as usize) {
        Some(p) => {
            *out = *p;
            true
        }
        None => false,
    }
}

#[no_mangle]
pub unsafe extern "C" fn fx_shader_free(s: *mut FxPreparedShader) {
    if !s.is_null() {
        drop(Box::from_raw(s));
    }
}
