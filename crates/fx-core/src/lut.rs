//! Zero-dependency Adobe/Iridas `.cube` 3D & 1D LUT parser -> 2D Hald RGBA32F strip packer.

use std::fs;
use std::path::Path;

#[derive(Debug, Clone)]
pub struct LutData {
    pub lut_size: u32,
    pub width: u32,
    pub height: u32,
    pub domain_min: [f32; 3],
    pub domain_max: [f32; 3],
    /// Row-major `height = N`, `width = N * N`, `RGBA32F` packed as `col = b * N + r`, `row = g`.
    pub pixels: Vec<f32>,
}

fn parse_triplet(line: &str) -> Result<[f32; 3], String> {
    let mut it = line.split_whitespace();
    let r = it
        .next()
        .ok_or("missing R")?
        .parse::<f32>()
        .map_err(|e| e.to_string())?;
    let g = it
        .next()
        .ok_or("missing G")?
        .parse::<f32>()
        .map_err(|e| e.to_string())?;
    let b = it
        .next()
        .ok_or("missing B")?
        .parse::<f32>()
        .map_err(|e| e.to_string())?;
    if !r.is_finite() || !g.is_finite() || !b.is_finite() {
        return Err("non-finite LUT value".to_string());
    }
    Ok([r, g, b])
}

fn resample_1d_channel(table: &[[f32; 3]], ch: usize, t: f32) -> f32 {
    let max_idx = (table.len() - 1) as f32;
    let pos = t.clamp(0.0, 1.0) * max_idx;
    let i0 = pos.floor() as usize;
    let i1 = (i0 + 1).min(table.len() - 1);
    let frac = pos - i0 as f32;
    table[i0][ch] + (table[i1][ch] - table[i0][ch]) * frac
}

pub fn parse_cube_lut_str(text: &str) -> Result<LutData, String> {
    let mut size_3d: Option<usize> = None;
    let mut size_1d: Option<usize> = None;
    let mut domain_min = [0.0_f32, 0.0, 0.0];
    let mut domain_max = [1.0_f32, 1.0, 1.0];
    let mut entries: Vec<[f32; 3]> = Vec::new();

    for raw_line in text.lines() {
        let line = raw_line.split('#').next().unwrap_or("").trim();
        if line.is_empty() {
            continue;
        }
        let upper = line.to_ascii_uppercase();
        if upper.starts_with("TITLE") {
            continue;
        }
        if upper.starts_with("LUT_3D_SIZE") {
            let v = line
                .split_whitespace()
                .nth(1)
                .ok_or("missing LUT_3D_SIZE value")?
                .parse::<usize>()
                .map_err(|e| e.to_string())?;
            if !(2..=65).contains(&v) {
                return Err(format!("LUT_3D_SIZE out of range (2..=65): {v}"));
            }
            size_3d = Some(v);
            entries.reserve(v * v * v);
            continue;
        }
        if upper.starts_with("LUT_1D_SIZE") {
            let v = line
                .split_whitespace()
                .nth(1)
                .ok_or("missing LUT_1D_SIZE value")?
                .parse::<usize>()
                .map_err(|e| e.to_string())?;
            if !(2..=65_536).contains(&v) {
                return Err(format!("LUT_1D_SIZE out of range (2..=65536): {v}"));
            }
            size_1d = Some(v);
            entries.reserve(v);
            continue;
        }
        if upper.starts_with("DOMAIN_MIN") {
            let rest = line[10..].trim();
            domain_min = parse_triplet(rest)?;
            continue;
        }
        if upper.starts_with("DOMAIN_MAX") {
            let rest = line[10..].trim();
            domain_max = parse_triplet(rest)?;
            continue;
        }
        if upper.starts_with("LUT_1D_INPUT_RANGE") || upper.starts_with("LUT_3D_INPUT_RANGE") {
            let mut it = line.split_whitespace().skip(1);
            let lo = it
                .next()
                .ok_or("missing input range min")?
                .parse::<f32>()
                .map_err(|e| e.to_string())?;
            let hi = it
                .next()
                .ok_or("missing input range max")?
                .parse::<f32>()
                .map_err(|e| e.to_string())?;
            domain_min = [lo, lo, lo];
            domain_max = [hi, hi, hi];
            continue;
        }

        // Data row: R G B
        entries.push(parse_triplet(line)?);
    }

    for i in 0..3 {
        if (domain_max[i] - domain_min[i]).abs() < 1e-6 {
            return Err("invalid LUT domain (max == min)".to_string());
        }
    }

    if let Some(n) = size_3d {
        let expected = n * n * n;
        if entries.len() != expected {
            return Err(format!(
                "LUT_3D_SIZE {n} expects {expected} rows, got {}",
                entries.len()
            ));
        }
        let width = (n * n) as u32;
        let height = n as u32;
        let mut pixels = vec![0.0_f32; n * n * n * 4];
        // .cube 3D order: R varies fastest, then G, then B.
        for b in 0..n {
            for g in 0..n {
                for r in 0..n {
                    let src = entries[b * n * n + g * n + r];
                    let col = b * n + r;
                    let dst = (g * (n * n) + col) * 4;
                    pixels[dst] = src[0];
                    pixels[dst + 1] = src[1];
                    pixels[dst + 2] = src[2];
                    pixels[dst + 3] = 1.0;
                }
            }
        }
        return Ok(LutData {
            lut_size: n as u32,
            width,
            height,
            domain_min,
            domain_max,
            pixels,
        });
    }

    if let Some(m) = size_1d {
        if entries.len() != m {
            return Err(format!(
                "LUT_1D_SIZE {m} expects {m} rows, got {}",
                entries.len()
            ));
        }
        // Resample 1D LUT into a 33^3 separable 3D Hald strip.
        let n = 33usize;
        let denom = (n - 1) as f32;
        let mut pixels = vec![0.0_f32; n * n * n * 4];
        for b in 0..n {
            let bv = resample_1d_channel(&entries, 2, b as f32 / denom);
            for g in 0..n {
                let gv = resample_1d_channel(&entries, 1, g as f32 / denom);
                for r in 0..n {
                    let rv = resample_1d_channel(&entries, 0, r as f32 / denom);
                    let col = b * n + r;
                    let dst = (g * (n * n) + col) * 4;
                    pixels[dst] = rv;
                    pixels[dst + 1] = gv;
                    pixels[dst + 2] = bv;
                    pixels[dst + 3] = 1.0;
                }
            }
        }
        return Ok(LutData {
            lut_size: n as u32,
            width: (n * n) as u32,
            height: n as u32,
            domain_min,
            domain_max,
            pixels,
        });
    }

    Err("missing LUT_3D_SIZE or LUT_1D_SIZE header".to_string())
}

pub fn load_cube_lut_file(path: &Path) -> Result<LutData, String> {
    let text = fs::read_to_string(path).map_err(|e| e.to_string())?;
    parse_cube_lut_str(&text)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_3d_cube_and_packs_hald_strip() {
        let mut s = String::from(
            "# test lut\nTITLE \"Identity 2\"\nDOMAIN_MIN 0.0 0.0 0.0\nDOMAIN_MAX 1.0 1.0 1.0\nLUT_3D_SIZE 2\n",
        );
        for b in 0..2 {
            for g in 0..2 {
                for r in 0..2 {
                    s.push_str(&format!("{r}.0 {g}.0 {b}.0\n"));
                }
            }
        }
        let lut = parse_cube_lut_str(&s).unwrap();
        assert_eq!(lut.lut_size, 2);
        assert_eq!(lut.width, 4);
        assert_eq!(lut.height, 2);
        // Check (r=1, g=0, b=1) -> col = 1*2 + 1 = 3, row = 0
        let idx = 3 * 4;
        assert_eq!(lut.pixels[idx], 1.0);
        assert_eq!(lut.pixels[idx + 1], 0.0);
        assert_eq!(lut.pixels[idx + 2], 1.0);
        assert_eq!(lut.pixels[idx + 3], 1.0);
    }

    #[test]
    fn parses_1d_cube_and_resamples_to_33() {
        let s = "LUT_1D_SIZE 2\n0.0 0.1 0.2\n1.0 0.9 0.8\n";
        let lut = parse_cube_lut_str(s).unwrap();
        assert_eq!(lut.lut_size, 33);
        assert_eq!(lut.width, 33 * 33);
        assert_eq!(lut.height, 33);
        // Black corner (0,0,0)
        assert!((lut.pixels[0] - 0.0).abs() < 1e-5);
        assert!((lut.pixels[1] - 0.1).abs() < 1e-5);
        assert!((lut.pixels[2] - 0.2).abs() < 1e-5);
        // White corner (r=32,g=32,b=32) -> col = 32*33+32 = 1088, row = 32
        let idx = (32 * 1089 + 1088) * 4;
        assert!((lut.pixels[idx] - 1.0).abs() < 1e-5);
        assert!((lut.pixels[idx + 1] - 0.9).abs() < 1e-5);
        assert!((lut.pixels[idx + 2] - 0.8).abs() < 1e-5);
    }

    #[test]
    fn rejects_bad_counts_and_sizes() {
        assert!(parse_cube_lut_str("LUT_3D_SIZE 2\n0 0 0\n").is_err());
        assert!(parse_cube_lut_str("LUT_3D_SIZE 99\n").is_err());
        assert!(parse_cube_lut_str("TITLE \"no size\"\n0 0 0\n").is_err());
        assert!(parse_cube_lut_str(
            "DOMAIN_MIN 1 1 1\nDOMAIN_MAX 1 1 1\nLUT_1D_SIZE 2\n0 0 0\n1 1 1\n"
        )
        .is_err());
    }
}
