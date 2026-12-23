<div align="center">

# OBS Plexus FX

<img src="https://count.getloli.com/@marek-codex.obs-plexus-fx?theme=booru-lewd" alt="README image loads — anime counter" width="480" />

<br />

![OBS Studio 33+](https://img.shields.io/badge/OBS%20Studio-33%2B-3CA0FF?style=flat-square&logo=obsstudio&logoColor=white)
![Rust + C++17](https://img.shields.io/badge/Built%20with-Rust%20%2B%20HLSL-A03CFF?style=flat-square&logo=rust&logoColor=white)
![Zero Qt6](https://img.shields.io/badge/Qt6-None%20(Zero%20Bloat)-4ED6A7?style=flat-square)
![Windows x64](https://img.shields.io/badge/Windows-x64-07111C?style=flat-square&logo=windows&logoColor=white)
[![License: MIT](https://img.shields.io/badge/license-MIT-4ED6A7?style=flat-square)](LICENSE)
[![Twitch](https://img.shields.io/badge/Twitch-marekcodex-A03CFF?style=flat-square&logo=twitch&logoColor=white)](https://twitch.tv/marekcodex)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support%20Plexus%20Forge-3CA0FF?style=flat-square&logo=kofi&logoColor=white)](https://ko-fi.com/marekcodex)

</div>

A free, lightweight, open-source **OBS Studio 33+** visual effects suite built by **Plexus Forge** (**MarekCodex**) — designed as a modern, zero-paywall, zero-overwhelm alternative to StreamFX (plus `3D Effect`, `Advanced Masks`, `Stroke Glow Shadow`, and `Source Clone`).

Every entry starts with **Quick Presets** + a handful of clean everyday controls, with **Show Advanced Settings** neatly tucked away until you actually need corner-pinning, per-corner radii, 2-color gradient outlines, `.cube` 3D LUTs, or floor reflection curves.

*(Looking for GPU blur, cinema bokeh, or frosted glass? Pair it with its sibling plugin [**obs-plexus-blur**](https://github.com/Marek-Codex/obs-plexus-blur)!)*

---

## What's Inside (8 Entries, 1 Tiny DLL)

| Entry in OBS | Type | Highlights |
| :--- | :--- | :--- |
| **`Plexus 3D Transform`** | Effect Filter | Perspective, Orthographic & exact **4-Corner Pin** homography (`f64`), **4-tap rotated-grid SSAA**, analytical AA edges, **Tile / Repeat** wrapping mode, depth shading, auto-expanding bounds, 7 presets |
| **`Plexus Shape & Mask`** | Effect Filter | Analytical SDF shapes (Rounded Rect w/ per-corner radius, Circle/Ellipse, Squircle, Polygon, Star, **Heart**, Gradient Wipe) + **cycle-safe Dynamic OBS Source masking** + **Static/Animated Image File masking** + **Adjustment Mask Mode** (localized Brightness/Contrast/Saturation/Hue/Tint without alpha cutout), 9 presets |
| **`Plexus Outline, Glow & Shadow`** | Effect Filter | True GPU **1+JFA Signed Distance Field** (`GS_RGBA16F` ping-pong) — solid or 2-color gradient outline (Outside/Center/Inside), outer glow, inner rim light, soft drop shadow, auto-expanding canvas, 6 presets |
| **`Plexus Color Grade`** | Effect Filter | Rec.709-preserving white balance 3×3, EV exposure + highlight roll-off, Lift/Gamma/Gain, shadows/highlights, skin-safe vibrance, split toning, alpha-aware sharpen, **zero-dep `.cube` 3D & 1D LUT loader**, vignette, 7 presets |
| **`Plexus Chroma Keyer`** | Effect Filter | 2-pass **linear-RGB screen-difference keyer** with Shadow Curtain Assist, Hair & Glass high-frequency detail recovery, alpha-only spatial choke & feather, energy-preserving luma-restored despill + ambient spill tint, diagnostic matte views (`Alpha B&W`, `Matte Status`, `Despilled RGB`), 6 presets |
| **`Plexus Source Mirror`** | Source | Zero-copy **or** once-per-tick double-buffered (Full / Half / Quarter) live clone of a **Specific Source/Scene**, **Current Program Scene**, or **Previous Program Scene** — deadlock-free recursion/cycle guards, cycle-safe live self-scene buffering, optional `Keep Target Fully Active` lease, lock-free audio mirroring, flips, **floor reflection fade gradient**, tint, 5 presets |
| **`Plexus Retro & Glitch`** | Effect Filter | Unified CRT (barrel curve, bezel, scanlines, Aperture Grille / Shadow / Slot phosphor masks, halation), VHS/NTSC (tracking wave, head-switch tear, YIQ chroma bleed, tape grain, interlace combing), digital RGB block glitch, radial/axial chromatic aberration, **8×8 Bayer ordered dither**, posterize, retro palettes (`#3CA0FF` Terminal, Game Boy DMG, Amber CRT, Custom Duotone), and GPU **Frame Rate Limit (1–60 fps)**, 8 presets |
| **`Plexus Custom Shader`** | Effect Filter | Zero-dep Rust shader preprocessor running full `.effect` files, `.shader` pixel snippets (`mainImage`), or inline code; auto-generates native OBS sliders/checkboxes/color pickers from `< widget_type = ... >` & `// @slider(...)` annotations; **6 built-in starter shaders** + 3 bundled examples; **1 Hz file hot-reload**; **lock-free audio reactivity** (`audio_rms`, `audio_peak`); inline HLSL compile error banner |

---

## Installation

### Option A: Windows Installer (Recommended)
1. Download **`obs-plexus-fx-1.0.0-windows-x64-installer.exe`** from [Releases](https://github.com/Marek-Codex/obs-plexus-fx/releases).
2. Close OBS Studio and run the installer.
   - Uses the official **OBS Studio 33+ flattened layout** (`obs-plexus-fx\obs-plexus-fx.dll` + `data\`, no `bin\64bit\`).

### Option B: Portable ZIP
1. Download **`obs-plexus-fx-1.0.0-windows-x64.zip`** from [Releases](https://github.com/Marek-Codex/obs-plexus-fx/releases).
2. Close OBS Studio and extract the `obs-plexus-fx` folder into:
   - **Standard Windows OBS:** `C:\ProgramData\obs-studio\plugins\` → `C:\ProgramData\obs-studio\plugins\obs-plexus-fx\obs-plexus-fx.dll` + `data\`
   - **Portable OBS (`portable_mode` / `--portable`):** `<OBS root>\plugins\` *(portable OBS ignores `ProgramData`)*
3. If upgrading via ZIP from an older layout, delete any legacy `obs-plexus-fx\bin\64bit\` folder after extracting.
4. Reopen OBS Studio.

---

## Building & Verifying from Source

Requires Windows x64, Rust (`stable-x86_64-pc-windows-msvc`), Visual Studio 2022 Build Tools (C++ + CMake + Ninja), and optionally [Inno Setup 6](https://jrsoftware.org/isinfo.php) for the `.exe` installer.

```powershell
# 1. Seed .deps\obs from sibling plugin workspace (no Qt6 required)
.\scripts\bootstrap-deps.ps1

# 2. Run Rust tests + clippy + release build (obs-plexus-fx.dll + fx_check.exe)
.\scripts\build.ps1

# 3. Run headless real-D3D11 libobs GPU verification across all 8 entries
.\scripts\test-gpu.ps1

# 4. Full release package (build + GPU check + dumpbin PE audit + ZIP + installer + SHA256SUMS.txt)
.\installer\package.ps1

# 5. Install locally into C:\ProgramData\obs-studio\plugins\obs-plexus-fx\ (close OBS first)
.\install.ps1
```

---

## Architecture

```text
obs-plexus-fx/
├── crates/fx-core/       # Pure zero-dep Rust math: 3D/4-corner homography, 1+JFA planner, WB/EV, .cube LUT parser, Retro uniforms, Custom Shader preprocessor, presets
├── crates/obs-fx-ffi/    # Thin extern "C" staticlib bridge (obs_fx_ffi.lib)
├── include/fx_ffi.h      # Shared C99/C++17 ABI header
├── data/shaders/         # 7 HLSL .effect shaders + 3 bundled example .shader templates (examples/)
├── data/locale/          # OBS locale strings (en-US.ini)
├── src/                  # Native libobs C++17 filters & Source Mirror (zero Qt6, zero FFmpeg)
├── tools/fx_check.cpp    # Headless libobs + libobs-d3d11 GPU E2E pixel verifier
└── installer/            # Inno Setup 6 script & PE-audited packaging script
```

## License

MIT — Copyright (c) 2026 Marek (Plexus Forge).
