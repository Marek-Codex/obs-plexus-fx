//! Pure `f64` projective 3D transform and 4-corner pin homography solver.

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxTransform3DInput {
    pub mode: i32, // 0=Perspective, 1=Orthographic, 2=CornerPin
    pub width: u32,
    pub height: u32,
    pub pitch_deg: f32,
    pub yaw_deg: f32,
    pub roll_deg: f32,
    pub pos_x: f32,
    pub pos_y: f32,
    pub pos_z: f32,
    pub scale_x: f32,
    pub scale_y: f32,
    pub shear_x: f32,
    pub shear_y: f32,
    pub pivot_x: f32,
    pub pivot_y: f32,
    pub fov_deg: f32,
    pub corners_uv: [f32; 8], // tl, tr, br, bl
    pub backface_cull: bool,
    pub auto_expand: bool,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct FxTransform3DPlan {
    pub valid: bool,
    pub culled: bool,
    pub is_identity: bool,
    pub pad_x: u32,
    pub pad_y: u32,
    pub out_width: u32,
    pub out_height: u32,
    pub h_inv_row0: [f32; 4],
    pub h_inv_row1: [f32; 4],
    pub h_inv_row2: [f32; 4],
    pub depth_row: [f32; 4],
}

#[repr(C)]
#[derive(Debug, Clone, Copy)]
pub struct FxTransform3DPreset {
    pub id: u32,
    pub mode: i32,
    pub pitch_deg: f32,
    pub yaw_deg: f32,
    pub roll_deg: f32,
    pub pos_x: f32,
    pub pos_y: f32,
    pub pos_z: f32,
    pub scale_x: f32,
    pub scale_y: f32,
    pub shear_x: f32,
    pub shear_y: f32,
    pub fov_deg: f32,
    pub depth_shade: f32,
    pub backface_cull: bool,
    pub auto_expand: bool,
}

type Mat3 = [[f64; 3]; 3];

fn mul3(a: &Mat3, b: &Mat3) -> Mat3 {
    let mut r = [[0.0; 3]; 3];
    for i in 0..3 {
        for j in 0..3 {
            r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
    }
    r
}

fn mul3_vec(m: &Mat3, v: [f64; 3]) -> [f64; 3] {
    [
        m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2],
        m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2],
        m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2],
    ]
}

fn adj3(m: &Mat3) -> (Mat3, f64) {
    let c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1];
    let c01 = -(m[1][0] * m[2][2] - m[1][2] * m[2][0]);
    let c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    let c10 = -(m[0][1] * m[2][2] - m[0][2] * m[2][1]);
    let c11 = m[0][0] * m[2][2] - m[0][2] * m[2][0];
    let c12 = -(m[0][0] * m[2][1] - m[0][1] * m[2][0]);
    let c20 = m[0][1] * m[1][2] - m[0][2] * m[1][1];
    let c21 = -(m[0][0] * m[1][2] - m[0][2] * m[1][0]);
    let c22 = m[0][0] * m[1][1] - m[0][1] * m[1][0];
    let det = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
    let adj = [[c00, c10, c20], [c01, c11, c21], [c02, c12, c22]];
    (adj, det)
}

fn invert3(m: &Mat3) -> Option<Mat3> {
    let (adj, det) = adj3(m);
    if !det.is_finite() || det.abs() < 1e-12 {
        return None;
    }
    let inv_det = 1.0 / det;
    let mut inv = [[0.0; 3]; 3];
    for i in 0..3 {
        for j in 0..3 {
            inv[i][j] = adj[i][j] * inv_det;
        }
    }
    Some(inv)
}

fn rot_x(rad: f64) -> Mat3 {
    let (s, c) = rad.sin_cos();
    [[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]]
}

fn rot_y(rad: f64) -> Mat3 {
    let (s, c) = rad.sin_cos();
    [[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]]
}

fn rot_z(rad: f64) -> Mat3 {
    let (s, c) = rad.sin_cos();
    [[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]]
}

fn is_default_corners(c: &[f32; 8]) -> bool {
    let target = [0.0_f32, 0.0, 1.0, 0.0, 1.0, 1.0, 0.0, 1.0];
    c.iter()
        .zip(target.iter())
        .all(|(a, b)| (a - b).abs() < 1e-4)
}

fn solve_corner_pin(c: &[f32; 8]) -> Option<(Mat3, [f64; 3])> {
    let (x0, y0) = (c[0] as f64, c[1] as f64);
    let (x1, y1) = (c[2] as f64, c[3] as f64);
    let (x2, y2) = (c[4] as f64, c[5] as f64);
    let (x3, y3) = (c[6] as f64, c[7] as f64);

    let dx1 = x1 - x2;
    let dy1 = y1 - y2;
    let dx2 = x3 - x2;
    let dy2 = y3 - y2;
    let sx = x0 - x1 + x2 - x3;
    let sy = y0 - y1 + y2 - y3;
    let denom = dx1 * dy2 - dx2 * dy1;
    if !denom.is_finite() || denom.abs() < 1e-9 {
        return None;
    }

    let g = (sx * dy2 - sy * dx2) / denom;
    let h = (dx1 * sy - dy1 * sx) / denom;
    if !g.is_finite() || !h.is_finite() {
        return None;
    }
    // Enforce positive homogeneous weights at all four corners (non-folding quad).
    if 1.0 + g <= 1e-4 || 1.0 + h <= 1e-4 || 1.0 + g + h <= 1e-4 {
        return None;
    }

    let a = x1 - x0 + g * x1;
    let b = x3 - x0 + h * x3;
    let d = y1 - y0 + g * y1;
    let e = y3 - y0 + h * y3;
    let mat = [[a, b, x0], [d, e, y0], [g, h, 1.0]];
    Some((mat, [g, h, 1.0]))
}

fn build_camera_homography(inp: &FxTransform3DInput) -> Option<(Mat3, [f64; 3], f64)> {
    let w = inp.width.max(1) as f64;
    let h = inp.height.max(1) as f64;
    let aspect = (w / h).max(1e-4);

    let sx = (inp.scale_x as f64).clamp(0.05, 5.0);
    let sy = (inp.scale_y as f64).clamp(0.05, 5.0);
    let shx = (inp.shear_x as f64).clamp(-1.5, 1.5);
    let shy = (inp.shear_y as f64).clamp(-1.5, 1.5);
    let px = (inp.pivot_x as f64).clamp(-0.5, 1.5);
    let py = (inp.pivot_y as f64).clamp(-0.5, 1.5);
    let tx = (inp.pos_x as f64).clamp(-2.0, 2.0) * aspect;
    let ty = (inp.pos_y as f64).clamp(-2.0, 2.0);
    let tz = (inp.pos_z as f64).clamp(-0.9, 3.0);

    let deg = std::f64::consts::PI / 180.0;
    let rot = mul3(
        &rot_z((inp.roll_deg as f64).clamp(-180.0, 180.0) * deg),
        &mul3(
            &rot_y((inp.yaw_deg as f64).clamp(-180.0, 180.0) * deg),
            &rot_x((inp.pitch_deg as f64).clamp(-180.0, 180.0) * deg),
        ),
    );

    // Local metric coords from source UV [u, v, 1]:
    // lx = (u - px) * aspect * sx, ly = (v - py) * sy
    // qx = lx + shx * ly, qy = ly + shy * lx
    let q_mat: Mat3 = [
        [aspect * sx, shx * sy, -(aspect * sx * px + shx * sy * py)],
        [shy * aspect * sx, sy, -(shy * aspect * sx * px + sy * py)],
        [0.0, 0.0, 1.0],
    ];

    // P = R * [qx, qy, 0] + [tx, ty, tz]
    let p_mat: Mat3 = [
        [
            rot[0][0] * q_mat[0][0] + rot[0][1] * q_mat[1][0],
            rot[0][0] * q_mat[0][1] + rot[0][1] * q_mat[1][1],
            rot[0][0] * q_mat[0][2] + rot[0][1] * q_mat[1][2] + tx,
        ],
        [
            rot[1][0] * q_mat[0][0] + rot[1][1] * q_mat[1][0],
            rot[1][0] * q_mat[0][1] + rot[1][1] * q_mat[1][1],
            rot[1][0] * q_mat[0][2] + rot[1][1] * q_mat[1][2] + ty,
        ],
        [
            rot[2][0] * q_mat[0][0] + rot[2][1] * q_mat[1][0],
            rot[2][0] * q_mat[0][1] + rot[2][1] * q_mat[1][1],
            rot[2][0] * q_mat[0][2] + rot[2][1] * q_mat[1][2] + tz,
        ],
    ];

    if inp.mode == 1 {
        // Orthographic projection
        let inv_a = 1.0 / aspect;
        let h_mat: Mat3 = [
            [
                p_mat[0][0] * inv_a,
                p_mat[0][1] * inv_a,
                p_mat[0][2] * inv_a + px,
            ],
            [p_mat[1][0], p_mat[1][1], p_mat[1][2] + py],
            [0.0, 0.0, 1.0],
        ];
        Some((h_mat, [0.0, 0.0, 1.0], 1.0))
    } else {
        // Perspective projection
        let fov_rad = (inp.fov_deg as f64).clamp(10.0, 130.0) * deg;
        let focal = 0.5 / (fov_rad * 0.5).tan();
        let inv_a = 1.0 / aspect;
        let w_row = [p_mat[2][0], p_mat[2][1], p_mat[2][2] + focal];
        let x_row = [
            p_mat[0][0] * focal * inv_a + px * w_row[0],
            p_mat[0][1] * focal * inv_a + px * w_row[1],
            p_mat[0][2] * focal * inv_a + px * w_row[2],
        ];
        let y_row = [
            p_mat[1][0] * focal + py * w_row[0],
            p_mat[1][1] * focal + py * w_row[1],
            p_mat[1][2] * focal + py * w_row[2],
        ];
        let depth_row = [w_row[0] / focal, w_row[1] / focal, w_row[2] / focal];
        Some(([x_row, y_row, w_row], depth_row, focal))
    }
}

pub fn solve_transform3d(inp: &FxTransform3DInput) -> FxTransform3DPlan {
    let w = inp.width.max(1);
    let h = inp.height.max(1);
    let wf = w as f64;
    let hf = h as f64;

    let mut plan = FxTransform3DPlan {
        valid: false,
        culled: false,
        is_identity: false,
        pad_x: 0,
        pad_y: 0,
        out_width: w,
        out_height: h,
        h_inv_row0: [1.0, 0.0, 0.0, 0.0],
        h_inv_row1: [0.0, 1.0, 0.0, 0.0],
        h_inv_row2: [0.0, 0.0, 1.0, 0.0],
        depth_row: [0.0, 0.0, 1.0, 0.0],
    };

    // Fast identity check
    let identity = if inp.mode == 2 {
        is_default_corners(&inp.corners_uv)
    } else {
        inp.pitch_deg.abs() < 1e-4
            && inp.yaw_deg.abs() < 1e-4
            && inp.roll_deg.abs() < 1e-4
            && inp.pos_x.abs() < 1e-4
            && inp.pos_y.abs() < 1e-4
            && inp.pos_z.abs() < 1e-4
            && (inp.scale_x - 1.0).abs() < 1e-4
            && (inp.scale_y - 1.0).abs() < 1e-4
            && inp.shear_x.abs() < 1e-4
            && inp.shear_y.abs() < 1e-4
    };
    if identity {
        plan.valid = true;
        plan.is_identity = true;
        return plan;
    }

    let (h_mat, depth_row, focal_ref) = if inp.mode == 2 {
        match solve_corner_pin(&inp.corners_uv) {
            Some((m, d)) => (m, d, 1.0),
            None => return plan,
        }
    } else {
        match build_camera_homography(inp) {
            Some(v) => v,
            None => return plan,
        }
    };

    // Project 4 unit corners for backface & auto-expand checks.
    let unit_corners = [
        [0.0, 0.0, 1.0],
        [1.0, 0.0, 1.0],
        [1.0, 1.0, 1.0],
        [0.0, 1.0, 1.0],
    ];
    let mut proj = [[0.0; 2]; 4];
    let mut min_w = f64::INFINITY;
    for (i, uc) in unit_corners.iter().enumerate() {
        let q = mul3_vec(&h_mat, *uc);
        min_w = min_w.min(q[2]);
        if q[2].abs() > 1e-6 {
            proj[i] = [q[0] / q[2], q[1] / q[2]];
        }
    }

    if min_w > 1e-5 {
        let ux = proj[1][0] - proj[0][0];
        let uy = proj[1][1] - proj[0][1];
        let vx = proj[3][0] - proj[0][0];
        let vy = proj[3][1] - proj[0][1];
        let signed_area = ux * vy - uy * vx;
        if signed_area <= 0.0 && inp.backface_cull {
            plan.valid = true;
            plan.culled = true;
            return plan;
        }
    }

    let mut pad_x: u32 = 0;
    let mut pad_y: u32 = 0;
    if inp.auto_expand && min_w > 0.05 * focal_ref.min(1.0) {
        let mut min_x = f64::INFINITY;
        let mut max_x = f64::NEG_INFINITY;
        let mut min_y = f64::INFINITY;
        let mut max_y = f64::NEG_INFINITY;
        for pt in &proj {
            min_x = min_x.min(pt[0]);
            max_x = max_x.max(pt[0]);
            min_y = min_y.min(pt[1]);
            max_y = max_y.max(pt[1]);
        }
        let over_x = (-min_x).max(max_x - 1.0).max(0.0);
        let over_y = (-min_y).max(max_y - 1.0).max(0.0);
        if over_x.is_finite() {
            pad_x = (over_x * wf).ceil().clamp(0.0, 512.0) as u32;
        }
        if over_y.is_finite() {
            pad_y = (over_y * hf).ceil().clamp(0.0, 512.0) as u32;
        }
    }

    let out_w = w + 2 * pad_x;
    let out_h = h + 2 * pad_y;
    let owf = out_w as f64;
    let ohf = out_h as f64;

    // Padded output UV = (inner_uv * in_size + pad) / out_size
    let pad_mat: Mat3 = [
        [wf / owf, 0.0, (pad_x as f64) / owf],
        [0.0, hf / ohf, (pad_y as f64) / ohf],
        [0.0, 0.0, 1.0],
    ];
    let h_out = mul3(&pad_mat, &h_mat);
    let mut h_inv = match invert3(&h_out) {
        Some(m) => m,
        None => return plan,
    };

    // Normalize h_inv by max abs entry for clean fp32 shader precision.
    let mut max_abs = 0.0_f64;
    for row in &h_inv {
        for &v in row {
            max_abs = max_abs.max(v.abs());
        }
    }
    if !max_abs.is_finite() || max_abs < 1e-12 {
        return plan;
    }
    let scale = 1.0 / max_abs;
    for row in &mut h_inv {
        for v in row.iter_mut() {
            *v *= scale;
        }
    }

    plan.valid = true;
    plan.pad_x = pad_x;
    plan.pad_y = pad_y;
    plan.out_width = out_w;
    plan.out_height = out_h;
    plan.h_inv_row0 = [
        h_inv[0][0] as f32,
        h_inv[0][1] as f32,
        h_inv[0][2] as f32,
        0.0,
    ];
    plan.h_inv_row1 = [
        h_inv[1][0] as f32,
        h_inv[1][1] as f32,
        h_inv[1][2] as f32,
        0.0,
    ];
    plan.h_inv_row2 = [
        h_inv[2][0] as f32,
        h_inv[2][1] as f32,
        h_inv[2][2] as f32,
        0.0,
    ];
    plan.depth_row = [
        depth_row[0] as f32,
        depth_row[1] as f32,
        depth_row[2] as f32,
        0.0,
    ];
    plan
}

pub const TRANSFORM3D_PRESETS: &[FxTransform3DPreset] = &[
    FxTransform3DPreset {
        id: 1, // Left Monitor Angle
        mode: 0,
        pitch_deg: 0.0,
        yaw_deg: 18.0,
        roll_deg: 0.0,
        pos_x: 0.0,
        pos_y: 0.0,
        pos_z: 0.08,
        scale_x: 1.0,
        scale_y: 1.0,
        shear_x: 0.0,
        shear_y: 0.0,
        fov_deg: 55.0,
        depth_shade: 0.22,
        backface_cull: true,
        auto_expand: true,
    },
    FxTransform3DPreset {
        id: 2, // Right Monitor Angle
        mode: 0,
        pitch_deg: 0.0,
        yaw_deg: -18.0,
        roll_deg: 0.0,
        pos_x: 0.0,
        pos_y: 0.0,
        pos_z: 0.08,
        scale_x: 1.0,
        scale_y: 1.0,
        shear_x: 0.0,
        shear_y: 0.0,
        fov_deg: 55.0,
        depth_shade: 0.22,
        backface_cull: true,
        auto_expand: true,
    },
    FxTransform3DPreset {
        id: 3, // Floating Studio Card
        mode: 0,
        pitch_deg: -8.0,
        yaw_deg: 12.0,
        roll_deg: -1.5,
        pos_x: 0.0,
        pos_y: 0.0,
        pos_z: 0.04,
        scale_x: 0.92,
        scale_y: 0.92,
        shear_x: 0.0,
        shear_y: 0.0,
        fov_deg: 52.0,
        depth_shade: 0.25,
        backface_cull: true,
        auto_expand: true,
    },
    FxTransform3DPreset {
        id: 4, // Tabletop Perspective
        mode: 0,
        pitch_deg: -38.0,
        yaw_deg: 0.0,
        roll_deg: 0.0,
        pos_x: 0.0,
        pos_y: 0.08,
        pos_z: 0.15,
        scale_x: 1.0,
        scale_y: 1.0,
        shear_x: 0.0,
        shear_y: 0.0,
        fov_deg: 58.0,
        depth_shade: 0.35,
        backface_cull: true,
        auto_expand: true,
    },
    FxTransform3DPreset {
        id: 5, // Isometric Panel
        mode: 1,
        pitch_deg: -25.0,
        yaw_deg: 30.0,
        roll_deg: -12.0,
        pos_x: 0.0,
        pos_y: 0.0,
        pos_z: 0.0,
        scale_x: 0.85,
        scale_y: 0.85,
        shear_x: 0.0,
        shear_y: 0.0,
        fov_deg: 55.0,
        depth_shade: 0.0,
        backface_cull: true,
        auto_expand: true,
    },
    FxTransform3DPreset {
        id: 6, // Horizontal Mirror Flip
        mode: 1,
        pitch_deg: 0.0,
        yaw_deg: 180.0,
        roll_deg: 0.0,
        pos_x: 0.0,
        pos_y: 0.0,
        pos_z: 0.0,
        scale_x: 1.0,
        scale_y: 1.0,
        shear_x: 0.0,
        shear_y: 0.0,
        fov_deg: 55.0,
        depth_shade: 0.0,
        backface_cull: false,
        auto_expand: false,
    },
    FxTransform3DPreset {
        id: 7, // Reset Neutral
        mode: 0,
        pitch_deg: 0.0,
        yaw_deg: 0.0,
        roll_deg: 0.0,
        pos_x: 0.0,
        pos_y: 0.0,
        pos_z: 0.0,
        scale_x: 1.0,
        scale_y: 1.0,
        shear_x: 0.0,
        shear_y: 0.0,
        fov_deg: 55.0,
        depth_shade: 0.0,
        backface_cull: true,
        auto_expand: false,
    },
];

pub fn get_preset(id: u32) -> Option<FxTransform3DPreset> {
    TRANSFORM3D_PRESETS.iter().copied().find(|p| p.id == id)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn neutral_input() -> FxTransform3DInput {
        FxTransform3DInput {
            mode: 0,
            width: 1920,
            height: 1080,
            pitch_deg: 0.0,
            yaw_deg: 0.0,
            roll_deg: 0.0,
            pos_x: 0.0,
            pos_y: 0.0,
            pos_z: 0.0,
            scale_x: 1.0,
            scale_y: 1.0,
            shear_x: 0.0,
            shear_y: 0.0,
            pivot_x: 0.5,
            pivot_y: 0.5,
            fov_deg: 55.0,
            corners_uv: [0.0, 0.0, 1.0, 0.0, 1.0, 1.0, 0.0, 1.0],
            backface_cull: true,
            auto_expand: false,
        }
    }

    fn apply_h(plan: &FxTransform3DPlan, u: f32, v: f32) -> (f32, f32) {
        let x = plan.h_inv_row0[0] * u + plan.h_inv_row0[1] * v + plan.h_inv_row0[2];
        let y = plan.h_inv_row1[0] * u + plan.h_inv_row1[1] * v + plan.h_inv_row1[2];
        let w = plan.h_inv_row2[0] * u + plan.h_inv_row2[1] * v + plan.h_inv_row2[2];
        (x / w, y / w)
    }

    #[test]
    fn identity_short_circuits() {
        let p = solve_transform3d(&neutral_input());
        assert!(p.valid && p.is_identity && !p.culled);
        assert_eq!(p.out_width, 1920);
        assert_eq!(p.out_height, 1080);
    }

    #[test]
    fn corner_pin_round_trips_exact_corners() {
        let mut inp = neutral_input();
        inp.mode = 2;
        inp.corners_uv = [0.12, 0.08, 0.91, 0.16, 0.85, 0.94, 0.06, 0.88];
        let p = solve_transform3d(&inp);
        assert!(p.valid && !p.is_identity && !p.culled);
        let targets = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)];
        for (i, (eu, ev)) in targets.iter().enumerate() {
            let (su, sv) = apply_h(&p, inp.corners_uv[i * 2], inp.corners_uv[i * 2 + 1]);
            assert!((su - eu).abs() < 1e-4, "corner {i} u: {su} != {eu}");
            assert!((sv - ev).abs() < 1e-4, "corner {i} v: {sv} != {ev}");
        }
    }

    #[test]
    fn concave_and_degenerate_corner_pins_rejected() {
        let mut inp = neutral_input();
        inp.mode = 2;
        // Bow-tie / self-intersecting quad
        inp.corners_uv = [0.0, 0.0, 1.0, 1.0, 1.0, 0.0, 0.0, 1.0];
        assert!(!solve_transform3d(&inp).valid);
        // Collinear degenerate quad
        inp.corners_uv = [0.0, 0.0, 0.5, 0.5, 1.0, 1.0, 0.25, 0.25];
        assert!(!solve_transform3d(&inp).valid);
    }

    #[test]
    fn backface_culling_works_and_flip_preset_renders() {
        let mut inp = neutral_input();
        inp.yaw_deg = 180.0;
        inp.backface_cull = true;
        let culled = solve_transform3d(&inp);
        assert!(culled.valid && culled.culled);

        inp.mode = 1;
        inp.backface_cull = false;
        let flip = solve_transform3d(&inp);
        assert!(flip.valid && !flip.culled);
        let (su, sv) = apply_h(&flip, 0.25, 0.4);
        assert!((su - 0.75).abs() < 1e-4);
        assert!((sv - 0.4).abs() < 1e-4);
    }

    #[test]
    fn auto_expand_pads_tilted_perspective_corners() {
        let mut inp = neutral_input();
        inp.yaw_deg = 25.0;
        inp.pos_z = 0.0;
        inp.auto_expand = true;
        let p = solve_transform3d(&inp);
        assert!(p.valid && !p.culled);
        assert!(p.out_width >= 1920 && p.out_height > 1080);
        // Center still maps to (0.5, 0.5)
        let (cu, cv) = apply_h(&p, 0.5, 0.5);
        assert!((cu - 0.5).abs() < 1e-2 && (cv - 0.5).abs() < 1e-2);
    }

    #[test]
    fn all_presets_solve_cleanly() {
        for preset in TRANSFORM3D_PRESETS {
            let mut inp = neutral_input();
            inp.mode = preset.mode;
            inp.pitch_deg = preset.pitch_deg;
            inp.yaw_deg = preset.yaw_deg;
            inp.roll_deg = preset.roll_deg;
            inp.pos_x = preset.pos_x;
            inp.pos_y = preset.pos_y;
            inp.pos_z = preset.pos_z;
            inp.scale_x = preset.scale_x;
            inp.scale_y = preset.scale_y;
            inp.shear_x = preset.shear_x;
            inp.shear_y = preset.shear_y;
            inp.fov_deg = preset.fov_deg;
            inp.backface_cull = preset.backface_cull;
            inp.auto_expand = preset.auto_expand;
            let plan = solve_transform3d(&inp);
            assert!(plan.valid && !plan.culled, "preset {} failed", preset.id);
        }
    }
}
