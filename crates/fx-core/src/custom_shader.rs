//! Zero-dependency HLSL custom shader preprocessor, parameter extractor, and built-in catalog.

pub const FX_MAX_SHADER_PARAMS: usize = 16;
pub const FX_SHADER_PARAM_FLOAT: i32 = 0;
pub const FX_SHADER_PARAM_INT: i32 = 1;
pub const FX_SHADER_PARAM_BOOL: i32 = 2;
pub const FX_SHADER_PARAM_COLOR: i32 = 3;

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxShaderParam {
    pub name: [u8; 64],
    pub label: [u8; 96],
    pub kind: i32,
    pub min_val: f32,
    pub max_val: f32,
    pub step_val: f32,
    pub default_val: [f32; 4],
}

impl Default for FxShaderParam {
    fn default() -> Self {
        Self {
            name: [0; 64],
            label: [0; 96],
            kind: FX_SHADER_PARAM_FLOAT,
            min_val: 0.0,
            max_val: 1.0,
            step_val: 0.01,
            default_val: [0.0; 4],
        }
    }
}

#[derive(Debug, Clone)]
pub struct PreparedShader {
    pub hlsl: String,
    pub params: Vec<FxShaderParam>,
    pub is_full_effect: bool,
}

#[derive(Debug, Clone, Copy)]
pub struct BuiltinShader {
    pub name: &'static str,
    pub source: &'static str,
}

pub const BUILTIN_SHADERS: &[BuiltinShader] = &[
    BuiltinShader {
        name: "Audio-Reactive #3CA0FF Pulse Ring",
        source: r#"// Audio-Reactive #3CA0FF Pulse Ring
// Pair with any OBS Audio Source for live beat rings.
uniform float ring_radius <
    string label = "Ring Radius";
    string widget_type = "slider";
    float minimum = 0.08;
    float maximum = 0.48;
    float step = 0.01;
> = 0.28;

uniform float ring_thickness <
    string label = "Ring Thickness";
    string widget_type = "slider";
    float minimum = 0.004;
    float maximum = 0.08;
    float step = 0.002;
> = 0.018;

uniform float audio_react <
    string label = "Audio Pulse Strength";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 3.0;
    float step = 0.05;
> = 1.25;

uniform float4 ring_color <
    string label = "Ring Color";
    string widget_type = "color";
> = {0.235, 0.627, 1.0, 1.0};

float4 mainImage(VertData v_in)
{
    float4 src = image.Sample(textureSampler, v_in.uv);
    float2 p = v_in.uv - 0.5;
    float aspect = uv_size.x / max(uv_size.y, 1.0);
    p.x *= aspect;

    float d = length(p);
    float pulse = audio_rms * audio_react * 0.14 + 0.015 * sin(elapsed_time * 3.0);
    float r = ring_radius + pulse;
    float dist = abs(d - r);

    float core = saturate(1.0 - dist / max(ring_thickness, 0.001));
    float glow = exp(-dist * 26.0) * (0.45 + audio_peak * audio_react * 0.85);
    float wave = 0.85 + 0.15 * sin(atan2(p.y, p.x) * 12.0 + elapsed_time * 4.0);
    float energy = saturate((core * 1.1 + glow * 0.75) * wave) * ring_color.a;

    float3 rgb = src.rgb + ring_color.rgb * energy;
    float a = saturate(max(src.a, energy * 0.9));
    return float4(saturate(rgb), a);
}
"#,
    },
    BuiltinShader {
        name: "Liquid Glass Wave",
        source: r#"// Liquid Glass Wave
uniform float wave_amp <
    string label = "Wave Amplitude";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 0.06;
    float step = 0.001;
> = 0.014;

uniform float wave_freq <
    string label = "Wave Frequency";
    string widget_type = "slider";
    float minimum = 2.0;
    float maximum = 36.0;
    float step = 0.5;
> = 14.0;

uniform float wave_speed <
    string label = "Wave Speed";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 8.0;
    float step = 0.1;
> = 2.4;

uniform float refract_split <
    string label = "Chromatic Split";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 1.0;
    float step = 0.02;
> = 0.35;

float4 mainImage(VertData v_in)
{
    float t = elapsed_time * wave_speed;
    float dx = sin(v_in.uv.y * wave_freq + t) * wave_amp;
    float dy = cos(v_in.uv.x * wave_freq * 0.85 - t * 0.8) * wave_amp * 0.7;
    float2 uvc = saturate(v_in.uv + float2(dx, dy));
    float2 split = float2(dx, dy) * refract_split;

    float4 sc = image.Sample(textureSampler, uvc);
    float r = image.Sample(textureSampler, saturate(uvc + split)).r;
    float b = image.Sample(textureSampler, saturate(uvc - split)).b;
    return float4(r, sc.g, b, sc.a);
}
"#,
    },
    BuiltinShader {
        name: "Cyberpunk Holo Grid",
        source: r#"// Cyberpunk Holo Grid Overlay
uniform float grid_density <
    string label = "Grid Density";
    string widget_type = "slider";
    float minimum = 4.0;
    float maximum = 48.0;
    float step = 1.0;
> = 18.0;

uniform float scroll_speed <
    string label = "Scroll Speed";
    string widget_type = "slider";
    float minimum = -4.0;
    float maximum = 4.0;
    float step = 0.1;
> = 0.6;

uniform float grid_opacity <
    string label = "Grid Opacity";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 1.0;
    float step = 0.02;
> = 0.42;

uniform float4 grid_color <
    string label = "Grid Color";
    string widget_type = "color";
> = {0.235, 0.627, 1.0, 1.0};

float4 mainImage(VertData v_in)
{
    float4 src = image.Sample(textureSampler, v_in.uv);
    float aspect = uv_size.x / max(uv_size.y, 1.0);
    float2 g_uv = float2(v_in.uv.x * aspect, v_in.uv.y + elapsed_time * scroll_speed * 0.12) * grid_density;
    float2 cell = abs(frac(g_uv - 0.5) - 0.5) / max(fwidth(g_uv), float2(1e-4, 1e-4));
    float line_m = 1.0 - saturate(min(cell.x, cell.y) * 0.65);

    float scan = 0.72 + 0.28 * sin(v_in.uv.y * 80.0 - elapsed_time * 5.0);
    float pulse = 1.0 + audio_rms * 1.2;
    float mask = saturate(line_m * grid_opacity * scan * pulse * grid_color.a);

    float3 rgb = saturate(src.rgb + grid_color.rgb * mask);
    return float4(rgb, max(src.a, mask * 0.5));
}
"#,
    },
    BuiltinShader {
        name: "Comic Halftone Dots",
        source: r#"// Comic Halftone Dots
uniform float dot_size <
    string label = "Dot Frequency";
    string widget_type = "slider";
    float minimum = 20.0;
    float maximum = 200.0;
    float step = 2.0;
> = 88.0;

uniform float angle_deg <
    string label = "Grid Angle (deg)";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 90.0;
    float step = 1.0;
> = 22.0;

uniform float monochrome <
    string label = "Monochrome Ink";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 1.0;
    float step = 0.05;
> = 0.0;

float4 mainImage(VertData v_in)
{
    float4 src = image.Sample(textureSampler, v_in.uv);
    if (src.a <= 1e-4)
        return src;

    float3 col = saturate(src.rgb / src.a);
    float rad = angle_deg * 0.0174532925;
    float s = sin(rad);
    float c = cos(rad);
    float aspect = uv_size.x / max(uv_size.y, 1.0);
    float2 p = float2((v_in.uv.x - 0.5) * aspect, v_in.uv.y - 0.5);
    float2 rp = float2(c * p.x - s * p.y, s * p.x + c * p.y) * dot_size;
    float2 cell = frac(rp) - 0.5;
    float dist = length(cell);

    float luma = dot(col, float3(0.2126, 0.7152, 0.0722));
    float radius = sqrt(saturate(luma)) * 0.54;
    float dot_mask = saturate((radius - dist) * 18.0 + 0.5);

    float3 color_dots = lerp(col * 0.14, min(col * 1.18, 1.0), dot_mask);
    float3 mono_dots = lerp(float3(0.05, 0.07, 0.10), float3(0.95, 0.96, 0.98), dot_mask);
    float3 out_rgb = lerp(color_dots, mono_dots, monochrome);
    return float4(out_rgb * src.a, src.a);
}
"#,
    },
    BuiltinShader {
        name: "Kaleidoscope Prism",
        source: r#"// Kaleidoscope Prism
uniform int segments <
    string label = "Mirror Segments";
    string widget_type = "slider";
    int minimum = 2;
    int maximum = 16;
    int step = 1;
> = 6;

uniform float spin_speed <
    string label = "Spin Speed";
    string widget_type = "slider";
    float minimum = -2.0;
    float maximum = 2.0;
    float step = 0.05;
> = 0.25;

uniform float zoom <
    string label = "Zoom";
    string widget_type = "slider";
    float minimum = 0.3;
    float maximum = 2.5;
    float step = 0.05;
> = 1.0;

float4 mainImage(VertData v_in)
{
    float2 p = (v_in.uv - 0.5) / max(zoom, 0.1);
    float r = length(p);
    float a = atan2(p.y, p.x) + elapsed_time * spin_speed;
    float seg = 6.28318530718 / max((float)segments, 2.0);
    a = abs(fmod(abs(a), seg) - seg * 0.5);
    float2 ku = float2(cos(a), sin(a)) * r + 0.5;
    ku = abs(frac(ku * 0.5) * 2.0 - 1.0);
    return image.Sample(textureSampler, ku);
}
"#,
    },
    BuiltinShader {
        name: "Neon Sobel Edge Detect",
        source: r#"// Neon Sobel Edge Detect
uniform float edge_gain <
    string label = "Edge Gain";
    string widget_type = "slider";
    float minimum = 0.5;
    float maximum = 8.0;
    float step = 0.1;
> = 2.8;

uniform float orig_blend <
    string label = "Original Underlay";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 1.0;
    float step = 0.02;
> = 0.25;

uniform float4 edge_color <
    string label = "Neon Edge Color";
    string widget_type = "color";
> = {0.235, 0.627, 1.0, 1.0};

float sample_luma(float2 uv)
{
    float3 c = image.Sample(textureSampler, saturate(uv)).rgb;
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 mainImage(VertData v_in)
{
    float2 px = uv_pixel_interval;
    float tl = sample_luma(v_in.uv + float2(-px.x, -px.y));
    float tc = sample_luma(v_in.uv + float2( 0.0,  -px.y));
    float tr = sample_luma(v_in.uv + float2( px.x, -px.y));
    float ml = sample_luma(v_in.uv + float2(-px.x,  0.0));
    float mr = sample_luma(v_in.uv + float2( px.x,  0.0));
    float bl = sample_luma(v_in.uv + float2(-px.x,  px.y));
    float bc = sample_luma(v_in.uv + float2( 0.0,   px.y));
    float br = sample_luma(v_in.uv + float2( px.x,  px.y));

    float gx = -tl - 2.0 * ml - bl + tr + 2.0 * mr + br;
    float gy = -tl - 2.0 * tc - tr + bl + 2.0 * bc + br;
    float edge = saturate(sqrt(gx * gx + gy * gy) * edge_gain);

    float4 src = image.Sample(textureSampler, v_in.uv);
    float3 base_col = src.rgb * orig_blend;
    float3 rgb = saturate(base_col + edge_color.rgb * edge * edge_color.a);
    return float4(rgb, max(src.a, edge));
}
"#,
    },
];

const RESERVED_UNIFORMS: &[&str] = &[
    "ViewProj",
    "image",
    "fx_input",
    "elapsed_time",
    "uv_size",
    "uv_pixel_interval",
    "uv_offset",
    "uv_scale",
    "rand_f",
    "loops",
    "local_time",
    "audio_rms",
    "audio_peak",
    "plexus_shader_mix",
];

fn write_fixed_str<const N: usize>(dst: &mut [u8; N], s: &str) {
    let bytes = s.as_bytes();
    let max_len = N.saturating_sub(1);
    let mut len = bytes.len().min(max_len);
    // Avoid splitting a UTF-8 codepoint.
    while len > 0 && !s.is_char_boundary(len) {
        len -= 1;
    }
    dst[..len].copy_from_slice(&bytes[..len]);
    dst[len] = 0;
}

fn humanize_name(name: &str) -> String {
    let mut out = String::new();
    for part in name.split('_').filter(|p| !p.is_empty()) {
        if !out.is_empty() {
            out.push(' ');
        }
        let mut chars = part.chars();
        if let Some(first) = chars.next() {
            for uc in first.to_uppercase() {
                out.push(uc);
            }
            out.push_str(chars.as_str());
        }
    }
    if out.is_empty() {
        name.to_string()
    } else {
        out
    }
}

fn strip_comments(src: &str) -> String {
    let bytes = src.as_bytes();
    let mut out = String::with_capacity(src.len());
    let mut i = 0;
    while i < bytes.len() {
        if i + 1 < bytes.len() && bytes[i] == b'/' && bytes[i + 1] == b'/' {
            while i < bytes.len() && bytes[i] != b'\n' {
                i += 1;
            }
            if i < bytes.len() {
                out.push('\n');
                i += 1;
            }
        } else if i + 1 < bytes.len() && bytes[i] == b'/' && bytes[i + 1] == b'*' {
            i += 2;
            while i + 1 < bytes.len() && !(bytes[i] == b'*' && bytes[i + 1] == b'/') {
                if bytes[i] == b'\n' {
                    out.push('\n');
                }
                i += 1;
            }
            if i + 1 < bytes.len() {
                i += 2;
            }
        } else {
            let ch = src[i..].chars().next().unwrap();
            out.push(ch);
            i += ch.len_utf8();
        }
    }
    out
}

fn has_ident(code: &str, ident: &str) -> bool {
    let bytes = code.as_bytes();
    let needle = ident.as_bytes();
    if needle.is_empty() || bytes.len() < needle.len() {
        return false;
    }
    let is_id = |b: u8| b.is_ascii_alphanumeric() || b == b'_';
    let mut pos = 0;
    while let Some(rel) = code[pos..].find(ident) {
        let start = pos + rel;
        let end = start + needle.len();
        let left_ok = start == 0 || !is_id(bytes[start - 1]);
        let right_ok = end == bytes.len() || !is_id(bytes[end]);
        if left_ok && right_ok {
            return true;
        }
        pos = start + 1;
    }
    false
}

fn has_decl_pair(code: &str, keyword: &str, name: &str) -> bool {
    let bytes = code.as_bytes();
    let kw_bytes = keyword.as_bytes();
    let is_id = |b: u8| b.is_ascii_alphanumeric() || b == b'_';
    let mut pos = 0;
    while let Some(rel) = code[pos..].find(keyword) {
        let start = pos + rel;
        let after = start + kw_bytes.len();
        let left_ok = start == 0 || !is_id(bytes[start - 1]);
        let right_ok = after < bytes.len() && bytes[after].is_ascii_whitespace();
        if left_ok && right_ok {
            let rest = code[after..].trim_start();
            let tok_end = rest
                .find(|c: char| !c.is_ascii_alphanumeric() && c != '_')
                .unwrap_or(rest.len());
            if &rest[..tok_end] == name {
                let after_name = rest[tok_end..].trim_start();
                if after_name.starts_with('{') || after_name.starts_with(';') {
                    return true;
                }
            }
        }
        pos = after;
    }
    false
}

fn has_func_def(code: &str, name: &str) -> bool {
    let bytes = code.as_bytes();
    let n_bytes = name.as_bytes();
    let is_id = |b: u8| b.is_ascii_alphanumeric() || b == b'_';
    let mut pos = 0;
    while let Some(rel) = code[pos..].find(name) {
        let start = pos + rel;
        let after = start + n_bytes.len();
        let left_ok = start == 0 || !is_id(bytes[start - 1]);
        let right_ok = after == bytes.len() || !is_id(bytes[after]);
        if left_ok && right_ok {
            // Confirm it's a definition `name(...) {` rather than a call inside technique
            let rest = code[after..].trim_start();
            if let Some(paren_rest) = rest.strip_prefix('(') {
                if let Some(close) = paren_rest.find(')') {
                    let after_paren = paren_rest[close + 1..].trim_start();
                    if after_paren.starts_with('{') {
                        return true;
                    }
                }
            }
        }
        pos = after;
    }
    false
}

fn has_uniform_decl(code: &str, name: &str) -> bool {
    let bytes = code.as_bytes();
    let is_id = |b: u8| b.is_ascii_alphanumeric() || b == b'_';
    let mut pos = 0;
    while let Some(rel) = code[pos..].find("uniform") {
        let start = pos + rel;
        let after = start + 7;
        let left_ok = start == 0 || !is_id(bytes[start - 1]);
        let right_ok = after < bytes.len() && bytes[after].is_ascii_whitespace();
        if left_ok && right_ok {
            let stmt_end = code[after..]
                .find(';')
                .map(|d| after + d)
                .unwrap_or(code.len());
            let rest = code[after..stmt_end].trim_start();
            let mut toks =
                rest.split(|c: char| c.is_ascii_whitespace() || c == '<' || c == '=' || c == '[');
            let _ty = toks.next();
            if let Some(decl_name) = toks.find(|t| !t.is_empty()) {
                if decl_name == name {
                    return true;
                }
            }
        }
        pos = after;
    }
    false
}

#[derive(Default)]
struct CommentHint {
    kind: Option<i32>,
    label: Option<String>,
    min_val: Option<f32>,
    max_val: Option<f32>,
    step_val: Option<f32>,
}

fn parse_quoted(s: &str) -> Option<String> {
    let first = s.find('"')?;
    let rest = &s[first + 1..];
    let second = rest.find('"')?;
    Some(rest[..second].to_string())
}

fn parse_comment_hint(comment_line: &str) -> Option<CommentHint> {
    let trimmed = comment_line.trim().trim_start_matches('/').trim();
    if !trimmed.starts_with('@') {
        return None;
    }
    let open = trimmed.find('(')?;
    let close = trimmed.rfind(')')?;
    if close <= open {
        return None;
    }
    let tag = trimmed[1..open].trim().to_ascii_lowercase();
    let args_str = &trimmed[open + 1..close];
    let mut hint = CommentHint::default();
    let label = parse_quoted(args_str);
    hint.label = label;

    let nums: Vec<f32> = args_str
        .split(',')
        .filter_map(|p| {
            let t = p.trim();
            if t.starts_with('"') {
                None
            } else {
                t.trim_end_matches('f').parse::<f32>().ok()
            }
        })
        .collect();

    match tag.as_str() {
        "slider" | "float" => {
            hint.kind = Some(FX_SHADER_PARAM_FLOAT);
            if nums.len() >= 2 {
                hint.min_val = Some(nums[0]);
                hint.max_val = Some(nums[1]);
            }
            if nums.len() >= 3 {
                hint.step_val = Some(nums[2]);
            }
            Some(hint)
        }
        "int" => {
            hint.kind = Some(FX_SHADER_PARAM_INT);
            if nums.len() >= 2 {
                hint.min_val = Some(nums[0]);
                hint.max_val = Some(nums[1]);
            }
            if nums.len() >= 3 {
                hint.step_val = Some(nums[2]);
            }
            Some(hint)
        }
        "bool" => {
            hint.kind = Some(FX_SHADER_PARAM_BOOL);
            Some(hint)
        }
        "color" => {
            hint.kind = Some(FX_SHADER_PARAM_COLOR);
            Some(hint)
        }
        _ => None,
    }
}

fn parse_annotation_block(block: &str, hint: &mut CommentHint) {
    for stmt in block.split(';') {
        let s = stmt.trim();
        let Some(eq) = s.find('=') else { continue };
        let lhs = s[..eq].trim().to_ascii_lowercase();
        let rhs = s[eq + 1..].trim();
        let key = lhs.split_whitespace().last().unwrap_or("");
        match key {
            "label" | "name" | "description" => {
                if let Some(q) = parse_quoted(rhs) {
                    hint.label = Some(q);
                }
            }
            "widget_type" => {
                if let Some(q) = parse_quoted(rhs) {
                    match q.to_ascii_lowercase().as_str() {
                        "color" => hint.kind = Some(FX_SHADER_PARAM_COLOR),
                        "checkbox" | "bool" => hint.kind = Some(FX_SHADER_PARAM_BOOL),
                        _ => {}
                    }
                }
            }
            "minimum" | "min" => {
                if let Ok(v) = rhs.trim_end_matches('f').parse::<f32>() {
                    hint.min_val = Some(v);
                }
            }
            "maximum" | "max" => {
                if let Ok(v) = rhs.trim_end_matches('f').parse::<f32>() {
                    hint.max_val = Some(v);
                }
            }
            "step" => {
                if let Ok(v) = rhs.trim_end_matches('f').parse::<f32>() {
                    hint.step_val = Some(v);
                }
            }
            _ => {}
        }
    }
}

fn parse_default_val(rhs: &str, kind: i32) -> [f32; 4] {
    let t = rhs.trim();
    if kind == FX_SHADER_PARAM_BOOL {
        let b = t.eq_ignore_ascii_case("true") || t == "1";
        return [if b { 1.0 } else { 0.0 }, 0.0, 0.0, 0.0];
    }
    if t.starts_with('{') && t.ends_with('}') {
        let inner = &t[1..t.len() - 1];
        let mut out = [0.0f32, 0.0, 0.0, 1.0];
        for (i, part) in inner.split(',').take(4).enumerate() {
            if let Ok(v) = part.trim().trim_end_matches('f').parse::<f32>() {
                out[i] = v;
            }
        }
        return out;
    }
    if let (Some(op), Some(cl)) = (t.find('('), t.rfind(')')) {
        if cl > op {
            let inner = &t[op + 1..cl];
            let mut out = [0.0f32, 0.0, 0.0, 1.0];
            for (i, part) in inner.split(',').take(4).enumerate() {
                if let Ok(v) = part.trim().trim_end_matches('f').parse::<f32>() {
                    out[i] = v;
                }
            }
            return out;
        }
    }
    let scalar = t.trim_end_matches('f').parse::<f32>().unwrap_or(0.0);
    if kind == FX_SHADER_PARAM_COLOR {
        [scalar, scalar, scalar, 1.0]
    } else {
        [scalar, 0.0, 0.0, 0.0]
    }
}

fn is_ident_char(b: u8) -> bool {
    b.is_ascii_alphanumeric() || b == b'_'
}

fn find_matching_angle(bytes: &[u8], start: usize) -> Option<usize> {
    let mut depth = 0usize;
    let mut in_str = false;
    let mut i = start;
    while i < bytes.len() {
        let b = bytes[i];
        if b == b'"' && (i == 0 || bytes[i - 1] != b'\\') {
            in_str = !in_str;
        } else if !in_str {
            if b == b'<' {
                depth += 1;
            } else if b == b'>' {
                depth = depth.saturating_sub(1);
                if depth == 0 {
                    return Some(i);
                }
            }
        }
        i += 1;
    }
    None
}

fn find_decl_semicolon(bytes: &[u8], start: usize) -> Option<usize> {
    let mut angle_depth = 0usize;
    let mut brace_depth = 0usize;
    let mut paren_depth = 0usize;
    let mut in_str = false;
    let mut i = start;
    while i < bytes.len() {
        let b = bytes[i];
        if b == b'"' && (i == 0 || bytes[i - 1] != b'\\') {
            in_str = !in_str;
        } else if !in_str {
            match b {
                b'<' => angle_depth += 1,
                b'>' => angle_depth = angle_depth.saturating_sub(1),
                b'{' => brace_depth += 1,
                b'}' => brace_depth = brace_depth.saturating_sub(1),
                b'(' => paren_depth += 1,
                b')' => paren_depth = paren_depth.saturating_sub(1),
                b';' if angle_depth == 0 && brace_depth == 0 && paren_depth == 0 => {
                    return Some(i);
                }
                _ => {}
            }
        }
        i += 1;
    }
    None
}

/// Parses and cleans `uniform` declarations (stripping DXSAS `< ... >` annotations and `= ...`
/// initializers) and optionally wraps snippet shaders (`mainImage`) into a full OBS `.effect`.
pub fn prepare_custom_shader(raw_source: &str) -> PreparedShader {
    let bytes = raw_source.as_bytes();
    let mut cleaned = String::with_capacity(raw_source.len() + 64);
    let mut params: Vec<FxShaderParam> = Vec::new();
    let mut pending_hint: Option<CommentHint> = None;

    let mut i = 0usize;
    let mut line_start = true;
    while i < bytes.len() {
        // Line comment
        if i + 1 < bytes.len() && bytes[i] == b'/' && bytes[i + 1] == b'/' {
            let end = raw_source[i..]
                .find('\n')
                .map(|d| i + d)
                .unwrap_or(raw_source.len());
            let line = &raw_source[i..end];
            if let Some(h) = parse_comment_hint(line) {
                pending_hint = Some(h);
            }
            cleaned.push_str(line);
            i = end;
            if i < bytes.len() {
                cleaned.push('\n');
                i += 1;
                line_start = true;
            }
            continue;
        }
        // Block comment
        if i + 1 < bytes.len() && bytes[i] == b'/' && bytes[i + 1] == b'*' {
            let end = raw_source[i + 2..]
                .find("*/")
                .map(|d| i + 2 + d + 2)
                .unwrap_or(raw_source.len());
            cleaned.push_str(&raw_source[i..end]);
            i = end;
            line_start = false;
            continue;
        }

        // Check for top-level `uniform` keyword
        let is_uniform = i + 7 <= bytes.len()
            && &bytes[i..i + 7] == b"uniform"
            && (i == 0 || !is_ident_char(bytes[i - 1]))
            && (i + 7 < bytes.len() && bytes[i + 7].is_ascii_whitespace());

        if is_uniform && line_start {
            if let Some(semi) = find_decl_semicolon(bytes, i + 7) {
                let stmt = &raw_source[i + 7..semi];
                let mut cur = stmt.trim_start();
                // Extract type token
                let ty_end = cur
                    .find(|c: char| c.is_ascii_whitespace())
                    .unwrap_or(cur.len());
                let ty = &cur[..ty_end];
                cur = cur[ty_end..].trim_start();
                // Extract identifier token
                let name_end = cur
                    .find(|c: char| !c.is_ascii_alphanumeric() && c != '_')
                    .unwrap_or(cur.len());
                let name = &cur[..name_end];
                let tail = &cur[name_end..];

                if !ty.is_empty() && !name.is_empty() {
                    let mut hint = pending_hint.take().unwrap_or_default();
                    let mut after_ann = tail.trim_start();

                    if after_ann.starts_with('<') {
                        let tail_bytes = after_ann.as_bytes();
                        if let Some(close_ang) = find_matching_angle(tail_bytes, 0) {
                            let ann_body = &after_ann[1..close_ang];
                            parse_annotation_block(ann_body, &mut hint);
                            after_ann = after_ann[close_ang + 1..].trim_start();
                        }
                    }

                    let default_rhs = after_ann.strip_prefix('=').map(|r| r.trim()).unwrap_or("");

                    // Preserve exact newlines so compiler error line numbers stay meaningful.
                    let orig_nl = raw_source[i..=semi].bytes().filter(|&b| b == b'\n').count();
                    cleaned.push_str(&format!("uniform {ty} {name};"));
                    for _ in 0..orig_nl {
                        cleaned.push('\n');
                    }

                    let reserved = RESERVED_UNIFORMS.contains(&name);
                    let supported_kind = match ty {
                        "float" => Some(FX_SHADER_PARAM_FLOAT),
                        "int" => Some(FX_SHADER_PARAM_INT),
                        "bool" => Some(FX_SHADER_PARAM_BOOL),
                        "float4" => Some(FX_SHADER_PARAM_COLOR),
                        _ => None,
                    };

                    if !reserved && params.len() < FX_MAX_SHADER_PARAMS {
                        if let Some(base_kind) = supported_kind {
                            let kind = hint.kind.unwrap_or(base_kind);
                            // Ensure widget kind stays compatible with HLSL uniform type.
                            let final_kind = match ty {
                                "float4" => FX_SHADER_PARAM_COLOR,
                                "bool" => FX_SHADER_PARAM_BOOL,
                                "int" => FX_SHADER_PARAM_INT,
                                _ => {
                                    if kind == FX_SHADER_PARAM_INT || kind == FX_SHADER_PARAM_BOOL {
                                        kind
                                    } else {
                                        FX_SHADER_PARAM_FLOAT
                                    }
                                }
                            };
                            let def = if !default_rhs.is_empty() {
                                parse_default_val(default_rhs, final_kind)
                            } else if final_kind == FX_SHADER_PARAM_COLOR {
                                [1.0, 1.0, 1.0, 1.0]
                            } else {
                                [0.0, 0.0, 0.0, 0.0]
                            };

                            let (mut min_v, mut max_v, mut step_v) = match final_kind {
                                FX_SHADER_PARAM_INT => (
                                    hint.min_val.unwrap_or(0.0),
                                    hint.max_val.unwrap_or(10.0),
                                    hint.step_val.unwrap_or(1.0),
                                ),
                                FX_SHADER_PARAM_BOOL => (0.0, 1.0, 1.0),
                                FX_SHADER_PARAM_COLOR => (0.0, 1.0, 0.01),
                                _ => (
                                    hint.min_val.unwrap_or(0.0),
                                    hint.max_val.unwrap_or(1.0),
                                    hint.step_val.unwrap_or(0.01),
                                ),
                            };

                            if final_kind == FX_SHADER_PARAM_FLOAT
                                || final_kind == FX_SHADER_PARAM_INT
                            {
                                if hint.min_val.is_none() && def[0] < min_v {
                                    min_v = def[0];
                                }
                                if hint.max_val.is_none() && def[0] > max_v {
                                    max_v = (def[0] * 2.0).max(min_v + 1.0);
                                }
                                if max_v <= min_v {
                                    max_v = min_v + 1.0;
                                }
                                if step_v <= 0.0 {
                                    step_v = if final_kind == FX_SHADER_PARAM_INT {
                                        1.0
                                    } else {
                                        0.01
                                    };
                                }
                            }

                            let mut p = FxShaderParam {
                                kind: final_kind,
                                min_val: min_v,
                                max_val: max_v,
                                step_val: step_v,
                                default_val: def,
                                ..Default::default()
                            };
                            write_fixed_str(&mut p.name, name);
                            let label_text = hint.label.unwrap_or_else(|| humanize_name(name));
                            write_fixed_str(&mut p.label, &label_text);
                            params.push(p);
                        }
                    }

                    i = semi + 1;
                    line_start = false;
                    continue;
                }
            }
        }

        let ch = raw_source[i..].chars().next().unwrap();
        cleaned.push(ch);
        if ch == '\n' {
            line_start = true;
        } else if !ch.is_ascii_whitespace() {
            if pending_hint.is_some() && !line_start {
                // Keep hint only across whitespace-only lines before `uniform`
            } else if ch != ' ' && ch != '\t' && ch != '\r' {
                pending_hint = None;
            }
            line_start = false;
        }
        i += ch.len_utf8();
    }

    let stripped = strip_comments(&cleaned);
    let is_full_effect = has_ident(&stripped, "technique");

    if is_full_effect {
        return PreparedShader {
            hlsl: cleaned,
            params,
            is_full_effect: true,
        };
    }

    // Snippet mode: prepend only missing standard OBS shader built-ins.
    let mut prelude = String::new();
    if !has_uniform_decl(&stripped, "ViewProj") {
        prelude.push_str("uniform float4x4 ViewProj;\n");
    }
    if !has_uniform_decl(&stripped, "image") {
        prelude.push_str("uniform texture2d image;\n");
    }
    for (u_name, u_decl) in [
        ("elapsed_time", "uniform float elapsed_time;\n"),
        ("uv_size", "uniform float2 uv_size;\n"),
        ("uv_pixel_interval", "uniform float2 uv_pixel_interval;\n"),
        ("uv_offset", "uniform float2 uv_offset;\n"),
        ("uv_scale", "uniform float2 uv_scale;\n"),
        ("rand_f", "uniform float rand_f;\n"),
        ("loops", "uniform int loops;\n"),
        ("local_time", "uniform float local_time;\n"),
        ("audio_rms", "uniform float audio_rms;\n"),
        ("audio_peak", "uniform float audio_peak;\n"),
        ("plexus_shader_mix", "uniform float plexus_shader_mix;\n"),
    ] {
        if !has_uniform_decl(&stripped, u_name) {
            prelude.push_str(u_decl);
        }
    }

    if !has_decl_pair(&stripped, "sampler_state", "textureSampler") {
        prelude.push_str(
            "sampler_state textureSampler { Filter = Linear; AddressU = Clamp; AddressV = Clamp; };\n",
        );
    }
    if !has_decl_pair(&stripped, "sampler_state", "linear_clamp") {
        prelude.push_str(
            "sampler_state linear_clamp { Filter = Linear; AddressU = Clamp; AddressV = Clamp; };\n",
        );
    }
    if !has_decl_pair(&stripped, "sampler_state", "linear_wrap") {
        prelude.push_str(
            "sampler_state linear_wrap { Filter = Linear; AddressU = Wrap; AddressV = Wrap; };\n",
        );
    }
    if !has_decl_pair(&stripped, "struct", "VertData") {
        prelude.push_str(
            "struct VertData {\n    float4 pos : POSITION;\n    float2 uv  : TEXCOORD0;\n};\n",
        );
    }
    if !has_func_def(&stripped, "VSDefault") {
        prelude.push_str(
            "VertData VSDefault(VertData v_in)\n{\n    VertData v_out;\n    v_out.pos = mul(float4(v_in.pos.xyz, 1.0), ViewProj);\n    v_out.uv = v_in.uv;\n    return v_out;\n}\n",
        );
    }

    let suffix = r#"
float4 PSPlexusCustomMain(VertData v_in) : TARGET
{
    float4 orig = image.Sample(textureSampler, v_in.uv);
    float4 fx = mainImage(v_in);
    return lerp(orig, fx, saturate(plexus_shader_mix));
}

technique Draw {
    pass {
        vertex_shader = VSDefault(v_in);
        pixel_shader  = PSPlexusCustomMain(v_in);
    }
}
"#;

    let mut full = String::with_capacity(prelude.len() + cleaned.len() + suffix.len() + 4);
    full.push_str(&prelude);
    full.push('\n');
    full.push_str(&cleaned);
    full.push('\n');
    full.push_str(suffix);

    PreparedShader {
        hlsl: full,
        params,
        is_full_effect: false,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn cstr_bytes(b: &[u8]) -> &str {
        let end = b.iter().position(|&c| c == 0).unwrap_or(b.len());
        std::str::from_utf8(&b[..end]).unwrap()
    }

    #[test]
    fn parses_dxsas_annotations_and_strips_initializers() {
        let src = r#"
uniform float swap_mix <
    string label = "Swap R/B";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 1.0;
    float step = 0.05;
> = 0.75;

uniform float4 tint_col <
    string label = "Accent Tint";
    string widget_type = "color";
> = {0.2, 0.6, 1.0, 1.0};

float4 mainImage(VertData v_in)
{
    float4 c = image.Sample(textureSampler, v_in.uv);
    return lerp(c, float4(c.b, c.g, c.r, c.a), swap_mix) * tint_col;
}
"#;
        let prep = prepare_custom_shader(src);
        assert!(!prep.is_full_effect);
        assert_eq!(prep.params.len(), 2);
        assert_eq!(cstr_bytes(&prep.params[0].name), "swap_mix");
        assert_eq!(cstr_bytes(&prep.params[0].label), "Swap R/B");
        assert_eq!(prep.params[0].kind, FX_SHADER_PARAM_FLOAT);
        assert!((prep.params[0].default_val[0] - 0.75).abs() < 1e-4);
        assert_eq!(prep.params[1].kind, FX_SHADER_PARAM_COLOR);
        assert!((prep.params[1].default_val[2] - 1.0).abs() < 1e-4);
        assert!(!prep.hlsl.contains("widget_type"));
        assert!(!prep.hlsl.contains("= 0.75"));
        assert!(prep.hlsl.contains("uniform float swap_mix;"));
        assert!(prep.hlsl.contains("technique Draw"));
    }

    #[test]
    fn parses_comment_annotations_and_full_effect_passthrough() {
        let src = r#"
uniform float4x4 ViewProj;
uniform texture2d image;
// @slider(0.0, 2.0, 0.1, "Glow Boost")
uniform float glow_boost = 1.2;
// @bool("Invert")
uniform bool do_invert = true;
// @color("Tint Color")
uniform float4 tint_color = float4(0.1, 0.2, 0.9, 1.0);

technique Draw {
    pass {
        vertex_shader = VSDefault(v_in);
        pixel_shader  = PS(v_in);
    }
}
"#;
        let prep = prepare_custom_shader(src);
        assert!(prep.is_full_effect);
        assert_eq!(prep.params.len(), 3);
        assert_eq!(cstr_bytes(&prep.params[0].label), "Glow Boost");
        assert!((prep.params[0].max_val - 2.0).abs() < 1e-4);
        assert_eq!(prep.params[1].kind, FX_SHADER_PARAM_BOOL);
        assert_eq!(prep.params[1].default_val[0], 1.0);
        assert_eq!(prep.params[2].kind, FX_SHADER_PARAM_COLOR);
        assert!((prep.params[2].default_val[2] - 0.9).abs() < 1e-4);
        assert!(!prep.hlsl.contains("PSPlexusCustomMain"));
    }

    #[test]
    fn all_builtin_starters_prepare_cleanly() {
        assert_eq!(BUILTIN_SHADERS.len(), 6);
        for (idx, b) in BUILTIN_SHADERS.iter().enumerate() {
            let prep = prepare_custom_shader(b.source);
            assert!(!prep.is_full_effect, "builtin {idx} should be snippet");
            assert!(
                !prep.params.is_empty(),
                "builtin {idx} should expose params"
            );
            assert!(
                prep.hlsl.contains("mainImage"),
                "builtin {idx} missing mainImage"
            );
            assert!(
                prep.hlsl.contains("technique Draw"),
                "builtin {idx} missing technique"
            );
            assert!(
                prep.hlsl.contains("struct VertData"),
                "builtin {idx} missing struct VertData"
            );
            assert!(
                prep.hlsl.contains("sampler_state textureSampler"),
                "builtin {idx} missing textureSampler"
            );
            assert!(
                prep.hlsl.contains("VertData VSDefault("),
                "builtin {idx} missing VSDefault"
            );
            assert!(
                !prep.hlsl.contains("widget_type"),
                "builtin {idx} leaked annotation"
            );
        }
    }
}
