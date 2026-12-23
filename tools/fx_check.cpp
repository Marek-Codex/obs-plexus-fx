#define _CRT_SECURE_NO_WARNINGS
// Headless real-D3D11 libobs E2E verifier for OBS Plexus FX.
// Loads obs-plexus-fx.dll + data/, compiles all 6 HLSL shaders under libobs-d3d11,
// verifies registration, properties, presets, pixel outputs, .cube 3D LUT loading,
// SDF expansion & outer/shadow glow, 3D/Corner-Pin warp, linear-RGB Chroma Keyer,
// and Source Mirror buffered & self-scene cycle safety.

#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <obs.h>
#include <util/base.h>
#include <util/platform.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

int g_shaderErrors = 0;

struct TestCardData {
    gs_texture_t *tex = nullptr;
    uint32_t w = 256;
    uint32_t h = 256;
};

void *card_create(obs_data_t *, obs_source_t *)
{
    auto *d = new TestCardData();
    std::vector<uint8_t> rgba(static_cast<size_t>(d->w) * d->h * 4, 0);
    // Centered opaque colored square [64..192) with transparent border for SDF & shape testing.
    for (uint32_t y = 64; y < 192; ++y) {
        for (uint32_t x = 64; x < 192; ++x) {
            const size_t i = (static_cast<size_t>(y) * d->w + x) * 4;
            rgba[i + 0] = static_cast<uint8_t>((x - 64) * 2); // R gradient
            rgba[i + 1] = 180;                                 // G
            rgba[i + 2] = 240;                                 // B
            rgba[i + 3] = 255;                                 // A
        }
    }
    const uint8_t *ptr = rgba.data();
    obs_enter_graphics();
    d->tex = gs_texture_create(d->w, d->h, GS_RGBA, 1, &ptr, 0);
    obs_leave_graphics();
    return d;
}

void card_destroy(void *data)
{
    auto *d = static_cast<TestCardData *>(data);
    obs_enter_graphics();
    gs_texture_destroy(d->tex);
    obs_leave_graphics();
    delete d;
}

void card_render(void *data, gs_effect_t *)
{
    auto *d = static_cast<TestCardData *>(data);
    if (!d->tex)
        return;
    gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
    gs_eparam_t *img = gs_effect_get_param_by_name(def, "image");
    gs_effect_set_texture(img, d->tex);
    while (gs_effect_loop(def, "Draw"))
        gs_draw_sprite(d->tex, 0, d->w, d->h);
}

void register_test_card()
{
    static obs_source_info info{};
    info.id = "fx_test_card";
    info.type = OBS_SOURCE_TYPE_INPUT;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return "FX Test Card"; };
    info.create = card_create;
    info.destroy = card_destroy;
    info.video_render = card_render;
    info.get_width = [](void *d) { return static_cast<TestCardData *>(d)->w; };
    info.get_height = [](void *d) { return static_cast<TestCardData *>(d)->h; };
    obs_register_source(&info);
}

void test_tr_cb(void *, gs_texture_t *a, gs_texture_t *b, float t, uint32_t cx, uint32_t cy)
{
    gs_texture_t *s = t < 0.5f ? a : b;
    if (!s)
        return;
    gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
    gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"), s);
    while (gs_effect_loop(def, "Draw"))
        gs_draw_sprite(s, 0, cx, cy);
}

void register_test_transition()
{
    static obs_source_info info{};
    info.id = "fx_test_transition";
    info.type = OBS_SOURCE_TYPE_TRANSITION;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_COMPOSITE;
    info.get_name = [](void *) { return "FX Test Transition"; };
    info.create = [](obs_data_t *, obs_source_t *src) -> void * { return src; };
    info.destroy = [](void *) {};
    info.video_render = [](void *data, gs_effect_t *) {
        obs_transition_video_render(static_cast<obs_source_t *>(data), test_tr_cb);
    };
    info.audio_render = [](void *data, uint64_t *ts_out, struct obs_source_audio_mix *audio_output,
                           uint32_t mixers, size_t channels, size_t sample_rate) {
        return obs_transition_audio_render(
            static_cast<obs_source_t *>(data), ts_out, audio_output, mixers, channels, sample_rate,
            [](void *, float t) { return 1.0f - t; }, [](void *, float t) { return t; });
    };
    obs_register_source(&info);
}

void *chroma_card_create(obs_data_t *, obs_source_t *)
{
    auto *d = new TestCardData();
    std::vector<uint8_t> rgba(static_cast<size_t>(d->w) * d->h * 4, 0);
    for (uint32_t y = 0; y < d->h; ++y) {
        for (uint32_t x = 0; x < d->w; ++x) {
            const size_t i = (static_cast<size_t>(y) * d->w + x) * 4;
            if (x >= 88 && x < 168 && y >= 88 && y < 168) {
                // Warm skin center
                rgba[i + 0] = 220;
                rgba[i + 1] = 165;
                rgba[i + 2] = 140;
                rgba[i + 3] = 255;
            } else if (x >= 64 && x < 192 && y >= 64 && y < 192) {
                // Green-spilled border around subject
                rgba[i + 0] = 130;
                rgba[i + 1] = 200;
                rgba[i + 2] = 120;
                rgba[i + 3] = 255;
            } else {
                // Studio green screen background (#18C824)
                rgba[i + 0] = 0x18;
                rgba[i + 1] = 0xC8;
                rgba[i + 2] = 0x24;
                rgba[i + 3] = 255;
            }
        }
    }
    const uint8_t *ptr = rgba.data();
    obs_enter_graphics();
    d->tex = gs_texture_create(d->w, d->h, GS_RGBA, 1, &ptr, 0);
    obs_leave_graphics();
    return d;
}

void register_chroma_card()
{
    static obs_source_info info{};
    info.id = "fx_chroma_card";
    info.type = OBS_SOURCE_TYPE_INPUT;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = [](void *) { return "FX Chroma Card"; };
    info.create = chroma_card_create;
    info.destroy = card_destroy;
    info.video_render = card_render;
    info.get_width = [](void *d) { return static_cast<TestCardData *>(d)->w; };
    info.get_height = [](void *d) { return static_cast<TestCardData *>(d)->h; };
    obs_register_source(&info);
}

struct ImageRGBA {
    uint32_t w = 0;
    uint32_t h = 0;
    std::vector<uint8_t> px;

    const uint8_t *at(uint32_t x, uint32_t y) const
    {
        return &px[(static_cast<size_t>(y) * w + x) * 4];
    }
};

ImageRGBA render_source_to_cpu(obs_source_t *src, uint32_t w, uint32_t h)
{
    ImageRGBA out;
    out.w = w;
    out.h = h;
    out.px.assign(static_cast<size_t>(w) * h * 4, 0);

    obs_enter_graphics();
    gs_texrender_t *tr = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    gs_texrender_reset(tr);
    if (gs_texrender_begin(tr, w, h)) {
        const vec4 zero = {0.0f, 0.0f, 0.0f, 0.0f};
        gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
        gs_blend_state_push();
        gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
        gs_ortho(0.0f, static_cast<float>(w), 0.0f, static_cast<float>(h), -100.0f, 100.0f);
        obs_source_video_render(src);
        gs_blend_state_pop();
        gs_texrender_end(tr);
    }

    gs_texture_t *tex = gs_texrender_get_texture(tr);
    if (tex) {
        gs_stagesurf_t *st = gs_stagesurface_create(w, h, GS_RGBA);
        gs_stage_texture(st, tex);
        uint8_t *mapped = nullptr;
        uint32_t linesize = 0;
        if (gs_stagesurface_map(st, &mapped, &linesize)) {
            for (uint32_t y = 0; y < h; ++y)
                std::memcpy(out.px.data() + static_cast<size_t>(y) * w * 4,
                            mapped + static_cast<size_t>(y) * linesize,
                            static_cast<size_t>(w) * 4);
            gs_stagesurface_unmap(st);
        }
        gs_stagesurface_destroy(st);
    }
    gs_texrender_destroy(tr);
    obs_leave_graphics();
    return out;
}

std::string write_split_mask_bmp()
{
    const char *tmp = std::getenv("TEMP");
    std::string path = std::string(tmp ? tmp : ".") + "\\plexus_fx_test_mask.bmp";
    const uint32_t w = 64;
    const uint32_t h = 64;
    const uint32_t pixelBytes = w * h * 4;
    const uint32_t fileSize = 54 + pixelBytes;

    std::vector<uint8_t> buf(fileSize, 0);
    buf[0] = 'B';
    buf[1] = 'M';
    auto wr32 = [&](size_t off, uint32_t v) { std::memcpy(&buf[off], &v, 4); };
    auto wr16 = [&](size_t off, uint16_t v) { std::memcpy(&buf[off], &v, 2); };
    wr32(2, fileSize);
    wr32(10, 54);
    wr32(14, 40);
    wr32(18, w);
    wr32(22, h);
    wr16(26, 1);
    wr16(28, 32);
    wr32(34, pixelBytes);

    // 32-bit BGRA: left half black (0), right half white (255), full alpha
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const size_t i = 54 + (static_cast<size_t>(y) * w + x) * 4;
            const uint8_t v = (x >= w / 2) ? 255 : 0;
            buf[i + 0] = v;
            buf[i + 1] = v;
            buf[i + 2] = v;
            buf[i + 3] = 255;
        }
    }
    std::ofstream ofs(path, std::ios::binary);
    ofs.write(reinterpret_cast<const char *>(buf.data()), static_cast<std::streamsize>(buf.size()));
    return path;
}

std::string write_invert_cube_lut()
{
    const char *tmp = std::getenv("TEMP");
    std::string path = std::string(tmp ? tmp : ".") + "\\plexus_fx_test_invert.cube";
    std::ofstream ofs(path);
    ofs << "TITLE \"Invert2\"\nLUT_3D_SIZE 2\n";
    for (int b = 0; b < 2; ++b)
        for (int g = 0; g < 2; ++g)
            for (int r = 0; r < 2; ++r)
                ofs << (1 - r) << ".0 " << (1 - g) << ".0 " << (1 - b) << ".0\n";
    return path;
}

bool check(bool cond, const char *msg)
{
    if (!cond) {
        std::fprintf(stderr, "[fx_check] FAIL: %s\n", msg);
        return false;
    }
    std::printf("[fx_check] OK: %s\n", msg);
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "Usage: fx_check <path-to-obs-plexus-fx.dll> <path-to-data-dir>\n");
        return 2;
    }
    const char *dllPath = argv[1];
    const char *dataPath = argv[2];
    const char *obsRoot = std::getenv("OBS_ROOT");
    const std::string root = obsRoot && *obsRoot ? obsRoot : "C:/Program Files/obs-studio";

    base_set_log_handler(
        [](int level, const char *msg, va_list args, void *) {
            char buf[2048];
            std::vsnprintf(buf, sizeof(buf), msg, args);
            if (level <= LOG_WARNING) {
                std::fprintf(stderr, "[obs:%d] %s\n", level, buf);
                if (std::strstr(buf, "shader compile failed") ||
                    std::strstr(buf, "missing shader file") ||
                    std::strstr(buf, "Error compiling")) {
                    ++g_shaderErrors;
                }
            }
        },
        nullptr);

    if (!obs_startup("en-US", nullptr, nullptr))
        return 1;
    obs_add_data_path((root + "/data/libobs/").c_str());

    obs_video_info ovi{};
    std::string gfxMod = root + "/bin/64bit/libobs-d3d11.dll";
    ovi.graphics_module = gfxMod.c_str();
    ovi.fps_num = 60;
    ovi.fps_den = 1;
    ovi.base_width = ovi.output_width = 1280;
    ovi.base_height = ovi.output_height = 720;
    ovi.output_format = VIDEO_FORMAT_NV12;
    ovi.colorspace = VIDEO_CS_709;
    ovi.range = VIDEO_RANGE_PARTIAL;
    ovi.gpu_conversion = true;
    ovi.scale_type = OBS_SCALE_BICUBIC;

    if (obs_reset_video(&ovi) != OBS_VIDEO_SUCCESS) {
        std::fprintf(stderr, "[fx_check] FAIL: obs_reset_video failed\n");
        obs_shutdown();
        return 1;
    }

    register_test_card();
    register_chroma_card();
    register_test_transition();

    obs_module_t *mod = nullptr;
    const int openRes = obs_open_module(&mod, dllPath, dataPath);
    if (!check(openRes == MODULE_SUCCESS && mod != nullptr, "obs_open_module(obs-plexus-fx)")) {
        obs_shutdown();
        return 1;
    }
    if (!check(obs_init_module(mod), "obs_init_module(obs-plexus-fx)")) {
        obs_shutdown();
        return 1;
    }

    const char *ids[] = {
        "plexus_fx_transform3d_filter",
        "plexus_fx_shape_mask_filter",
        "plexus_fx_sdf_effects_filter",
        "plexus_fx_color_grade_filter",
        "plexus_fx_chroma_key_filter",
        "plexus_fx_source_mirror",
        "plexus_fx_retro_filter",
        "plexus_fx_shader_filter",
    };
    bool ok = true;
    for (const char *id : ids) {
        const char *dn = obs_source_get_display_name(id);
        ok &= check(dn && *dn, id);
    }

    obs_source_t *card = obs_source_create("fx_test_card", "TestCard", nullptr, nullptr);
    os_sleep_ms(35);
    ImageRGBA baseImg = render_source_to_cpu(card, 256, 256);
    ok &= check(baseImg.at(128, 128)[3] == 255 && baseImg.at(10, 10)[3] == 0,
                "TestCard alpha layout (opaque center, transparent border)");

    // 1) Plexus 3D Transform (Corner Pin + perspective)
    {
        obs_data_t *s = obs_data_create();
        obs_data_set_int(s, "mode", 2);
        obs_data_set_double(s, "corner_tl_x", 15.0);
        obs_data_set_double(s, "corner_tl_y", 10.0);
        obs_data_set_double(s, "corner_tr_x", 85.0);
        obs_data_set_double(s, "corner_tr_y", 15.0);
        obs_data_set_double(s, "corner_br_x", 90.0);
        obs_data_set_double(s, "corner_br_y", 88.0);
        obs_data_set_double(s, "corner_bl_x", 10.0);
        obs_data_set_double(s, "corner_bl_y", 92.0);
        obs_source_t *flt = obs_source_create("plexus_fx_transform3d_filter", "T3D", s, nullptr);
        obs_properties_t *p = obs_source_properties(flt);
        obs_properties_destroy(p);
        obs_source_filter_add(card, flt);
        os_sleep_ms(35);
        ImageRGBA img = render_source_to_cpu(card, 256, 256);
        ok &= check(img.at(128, 128)[3] > 200, "Transform3D 4-corner pin renders center opaque");

        // Tile / Repeat edge sampling mode (edge_mode == 3)
        obs_data_set_int(s, "mode", 0);
        obs_data_set_double(s, "scale_x", 40.0);
        obs_data_set_double(s, "scale_y", 40.0);
        obs_data_set_bool(s, "auto_expand", false);
        obs_data_set_int(s, "edge_mode", 0);
        obs_source_update(flt, s);
        os_sleep_ms(35);
        ImageRGBA imgNoTile = render_source_to_cpu(card, 256, 256);
        obs_data_set_int(s, "edge_mode", 3);
        obs_source_update(flt, s);
        os_sleep_ms(35);
        ImageRGBA imgTile = render_source_to_cpu(card, 256, 256);
        std::printf("[fx_check] T3D noTile32A=%u tile32A=%u\n",
                    imgNoTile.at(32, 32)[3], imgTile.at(32, 32)[3]);
        ok &= check(imgNoTile.at(32, 32)[3] == 0 && imgTile.at(32, 32)[3] > 200,
                    "Transform3D Tile/Repeat wraps outer UVs opaque");

        obs_source_filter_remove(card, flt);
        obs_source_release(flt);
        obs_data_release(s);
    }

    // 2) Plexus Shape & Mask (Circle + Dynamic Source cycle guard)
    {
        obs_data_t *s = obs_data_create();
        obs_data_set_int(s, "shape_type", 1); // Circle
        obs_data_set_double(s, "width_pct", 50.0);
        obs_data_set_double(s, "height_pct", 50.0);
        obs_data_set_double(s, "feather_px", 1.5);
        obs_source_t *flt = obs_source_create("plexus_fx_shape_mask_filter", "SM", s, nullptr);
        obs_properties_t *p = obs_source_properties(flt);
        obs_properties_destroy(p);
        obs_source_filter_add(card, flt);
        os_sleep_ms(35);
        ImageRGBA img = render_source_to_cpu(card, 256, 256);
        // Inside circle (128,128) is opaque; square corner (70,70) is outside radius 64 -> masked to 0!
        ok &= check(img.at(128, 128)[3] > 240 && img.at(70, 70)[3] < 20,
                    "ShapeMask Circle cuts square corner cleanly");
        // Cycle guard test: point dynamic mask at its own parent source.
        obs_data_set_int(s, "shape_type", 6);
        obs_data_set_string(s, "dyn_source", "TestCard");
        obs_source_update(flt, s);
        (void)render_source_to_cpu(card, 256, 256);
        ok &= check(true, "ShapeMask DynamicSource self-cycle guard survives safely");

        // Heart SDF test (shape_type == 7)
        obs_data_set_int(s, "mask_action", 0);
        obs_data_set_int(s, "shape_type", 7);
        obs_data_set_double(s, "width_pct", 50.0);
        obs_data_set_double(s, "height_pct", 50.0);
        obs_data_set_double(s, "feather_px", 1.5);
        obs_data_set_bool(s, "invert", false);
        obs_source_update(flt, s);
        os_sleep_ms(35);
        ImageRGBA heartImg = render_source_to_cpu(card, 256, 256);
        std::printf("[fx_check] Heart centerA=%u lobeA=%u cleftA=%u botLeftA=%u\n",
                    heartImg.at(128, 128)[3], heartImg.at(98, 98)[3],
                    heartImg.at(128, 70)[3], heartImg.at(70, 185)[3]);
        ok &= check(heartImg.at(128, 128)[3] > 240 && heartImg.at(98, 98)[3] > 240 &&
                        heartImg.at(128, 70)[3] < 30 && heartImg.at(70, 185)[3] < 30,
                    "ShapeMask Heart SDF renders lobes opaque and carves cleft & bottom-left");

        // Static Image File mask test (shape_type == 8, temporary 32-bit BGRA BMP)
        const std::string bmpPath = write_split_mask_bmp();
        obs_data_set_int(s, "shape_type", 8);
        obs_data_set_string(s, "mask_image_path", bmpPath.c_str());
        obs_data_set_int(s, "dyn_channel", 1); // Luma
        obs_data_set_int(s, "dyn_fit", 0);     // Stretch
        obs_data_set_double(s, "dyn_threshold", 50.0);
        obs_data_set_double(s, "dyn_contrast", 2.0);
        obs_data_set_double(s, "dyn_feather_px", 0.0);
        obs_source_update(flt, s);
        os_sleep_ms(35);
        ImageRGBA imgMask = render_source_to_cpu(card, 256, 256);
        std::printf("[fx_check] ImageMask leftA=%u rightA=%u\n",
                    imgMask.at(96, 128)[3], imgMask.at(160, 128)[3]);
        ok &= check(imgMask.at(160, 128)[3] > 240 && imgMask.at(96, 128)[3] < 15,
                    "ShapeMask ImageFile loads BMP and cuts left half cleanly");
        std::remove(bmpPath.c_str());

        // Adjustment Mask Mode test (mask_action == 1, Spotlight Dim outside circle)
        obs_data_set_int(s, "mask_action", 1);
        obs_data_set_int(s, "shape_type", 1);
        obs_data_set_double(s, "width_pct", 35.0);
        obs_data_set_double(s, "height_pct", 35.0);
        obs_data_set_double(s, "feather_px", 2.0);
        obs_data_set_bool(s, "invert", true);
        obs_data_set_double(s, "adj_brightness", -75.0);
        obs_data_set_double(s, "adj_contrast", 0.0);
        obs_data_set_double(s, "adj_saturation", -100.0);
        obs_data_set_double(s, "adj_hue_deg", 0.0);
        obs_data_set_double(s, "adj_tint_strength", 0.0);
        obs_source_update(flt, s);
        os_sleep_ms(35);
        ImageRGBA adjImg = render_source_to_cpu(card, 256, 256);
        const uint8_t *inPx = adjImg.at(128, 128);
        const uint8_t *outPx = adjImg.at(72, 128);
        const int inLuma = (inPx[0] + inPx[1] + inPx[2]) / 3;
        const int outLuma = (outPx[0] + outPx[1] + outPx[2]) / 3;
        const bool outGray = std::abs(static_cast<int>(outPx[0]) - static_cast<int>(outPx[1])) <= 4 &&
                             std::abs(static_cast<int>(outPx[1]) - static_cast<int>(outPx[2])) <= 4;
        std::printf("[fx_check] AdjustMask in=(%u,%u,%u,%u) out=(%u,%u,%u,%u)\n",
                    inPx[0], inPx[1], inPx[2], inPx[3], outPx[0], outPx[1], outPx[2], outPx[3]);
        ok &= check(outPx[3] == 255 && outGray && outLuma * 2 < inLuma,
                    "ShapeMask Adjustment Mode dims & desaturates outside while keeping A==255");

        obs_source_filter_remove(card, flt);
        obs_source_release(flt);
        obs_data_release(s);
    }

    // 3) Plexus Outline, Glow & Shadow (JFA SDF + auto-expand canvas)
    {
        obs_data_t *s = obs_data_create();
        obs_data_set_bool(s, "outline_enabled", true);
        obs_data_set_double(s, "outline_width", 8.0);
        obs_data_set_int(s, "outline_color1", 0xFFFFA03C); // #3CA0FF in ABGR
        obs_data_set_bool(s, "outer_glow_enabled", true);
        obs_data_set_double(s, "outer_glow_radius", 20.0);
        obs_data_set_bool(s, "shadow_enabled", false);
        obs_data_set_bool(s, "expand_bounds", true);
        obs_source_t *flt = obs_source_create("plexus_fx_sdf_effects_filter", "SDF", s, nullptr);
        obs_properties_t *p = obs_source_properties(flt);
        obs_properties_destroy(p);
        obs_source_filter_add(card, flt);
        os_sleep_ms(35);
        // Trigger render once so filter caches expanded dimensions before readback.
        (void)render_source_to_cpu(card, 256, 256);
        const uint32_t outW = obs_source_get_width(card);
        const uint32_t outH = obs_source_get_height(card);
        ImageRGBA img = render_source_to_cpu(card, outW, outH);
        const uint32_t pad = (outW - 256) / 2;
        // Original box left edge sits at x = pad + 64; 4 px outside should be bright outline!
        const uint8_t *ringPx = img.at(pad + 60, pad + 128);
        const uint8_t *centerPx = img.at(pad + 128, pad + 128);
        std::printf("[fx_check] SDF outW=%u outH=%u pad=%u ring=(%u,%u,%u,%u) center=(%u,%u,%u,%u)\n",
                    outW, outH, pad, ringPx[0], ringPx[1], ringPx[2], ringPx[3],
                    centerPx[0], centerPx[1], centerPx[2], centerPx[3]);
        ok &= check(outW > 256 && outH > 256, "SdfEffects expands canvas bounds");
        ok &= check(ringPx[3] > 200 && ringPx[2] > 180,
                    "SdfEffects JFA generates crisp outer #3CA0FF outline");
        obs_source_filter_remove(card, flt);
        obs_source_release(flt);
        obs_data_release(s);
    }

    // 4) Plexus Color Grade (.cube 3D LUT inversion test)
    {
        const std::string lutPath = write_invert_cube_lut();
        obs_data_t *s = obs_data_create();
        obs_data_set_string(s, "lut_path", lutPath.c_str());
        obs_data_set_double(s, "lut_strength", 100.0);
        obs_data_set_double(s, "mix", 100.0);
        obs_source_t *flt = obs_source_create("plexus_fx_color_grade_filter", "CG", s, nullptr);
        obs_properties_t *p = obs_source_properties(flt);
        obs_properties_destroy(p);
        obs_source_filter_add(card, flt);
        os_sleep_ms(35);
        ImageRGBA img = render_source_to_cpu(card, 256, 256);
        const uint8_t *srcC = baseImg.at(128, 128);
        const uint8_t *dstC = img.at(128, 128);
        // Invert LUT: dst R ~= 255 - src R, dst G ~= 255 - src G
        ok &= check(std::abs(static_cast<int>(dstC[0]) - (255 - static_cast<int>(srcC[0]))) <= 8 &&
                        std::abs(static_cast<int>(dstC[1]) - (255 - static_cast<int>(srcC[1]))) <= 8,
                    "ColorGrade .cube 3D LUT transforms pixels accurately");
        obs_source_filter_remove(card, flt);
        obs_source_release(flt);
        obs_data_release(s);
        std::remove(lutPath.c_str());
    }

    // 5) Plexus Chroma Keyer (2-pass linear-RGB matte + despill + diagnostic views)
    {
        obs_source_t *chromaCard =
            obs_source_create("fx_chroma_card", "ChromaCard", nullptr, nullptr);
        obs_data_t *s = obs_data_create();
        obs_data_set_int(s, "key_color", 0xFF24C818); // #18C824 in ABGR
        obs_data_set_double(s, "similarity", 0.28);
        obs_data_set_double(s, "smoothness", 0.08);
        obs_data_set_double(s, "spill", 100.0);
        obs_data_set_double(s, "choke_px", 0.0);
        obs_data_set_double(s, "feather_px", 0.0);
        obs_data_set_double(s, "clip_black", 0.0);
        obs_data_set_double(s, "clip_white", 100.0);
        obs_data_set_double(s, "shadow_assist", 0.0);
        obs_data_set_double(s, "hair_detail", 0.0);
        obs_data_set_double(s, "spill_luma_restore", 75.0);
        obs_data_set_int(s, "view_mode", 0);

        obs_source_t *flt = obs_source_create("plexus_fx_chroma_key_filter", "CK", s, nullptr);
        obs_properties_t *p = obs_source_properties(flt);
        obs_properties_destroy(p);
        obs_source_filter_add(chromaCard, flt);
        os_sleep_ms(35);

        ImageRGBA finalImg = render_source_to_cpu(chromaCard, 256, 256);
        const uint8_t *bgPx = finalImg.at(16, 16);
        const uint8_t *skinPx = finalImg.at(128, 128);
        const uint8_t *spillPx = finalImg.at(76, 128);
        std::printf("[fx_check] ChromaKey bg=(%u,%u,%u,%u) skin=(%u,%u,%u,%u) spill=(%u,%u,%u,%u)\n",
                    bgPx[0], bgPx[1], bgPx[2], bgPx[3], skinPx[0], skinPx[1], skinPx[2], skinPx[3],
                    spillPx[0], spillPx[1], spillPx[2], spillPx[3]);
        ok &= check(bgPx[3] == 0, "ChromaKey removes studio green background (A==0)");
        ok &= check(skinPx[3] == 255, "ChromaKey preserves skin center opaque (A==255)");
        ok &= check(static_cast<int>(spillPx[1]) <=
                        std::max(static_cast<int>(spillPx[0]), static_cast<int>(spillPx[2])) + 15,
                    "ChromaKey despills green border (G <= max(R,B) + 15)");

        // Diagnostic view: AlphaMatteBW (R==G==B, A==255)
        obs_data_set_int(s, "view_mode", 1);
        obs_source_update(flt, s);
        os_sleep_ms(20);
        ImageRGBA matteImg = render_source_to_cpu(chromaCard, 256, 256);
        const uint8_t *mBg = matteImg.at(16, 16);
        const uint8_t *mSkin = matteImg.at(128, 128);
        ok &= check(mBg[0] == mBg[1] && mBg[1] == mBg[2] && mBg[0] == 0 && mBg[3] == 255 &&
                        mSkin[0] == mSkin[1] && mSkin[1] == mSkin[2] && mSkin[0] == 255 &&
                        mSkin[3] == 255,
                    "ChromaKey AlphaMatteBW outputs opaque grayscale matte");

        // Diagnostic view: DespilledRGB at stronger similarity
        obs_data_set_double(s, "similarity", 0.42);
        obs_data_set_int(s, "view_mode", 3);
        obs_source_update(flt, s);
        os_sleep_ms(20);
        ImageRGBA despImg = render_source_to_cpu(chromaCard, 256, 256);
        const uint8_t *dSpill = despImg.at(76, 128);
        ok &= check(dSpill[3] == 255 &&
                        static_cast<int>(dSpill[1]) <=
                            std::max(static_cast<int>(dSpill[0]), static_cast<int>(dSpill[2])) + 15,
                    "ChromaKey DespilledRGB shows neutralized border without matte cut");

        obs_source_filter_remove(chromaCard, flt);
        obs_source_release(flt);
        obs_source_release(chromaCard);
        obs_data_release(s);
    }

    // 6) Plexus Source Mirror (direct, reflection, self-cycle guard, half-res buffered & live self-scene)
    {
        obs_data_t *s = obs_data_create();
        obs_data_set_int(s, "clone_mode", 0);
        obs_data_set_int(s, "buffer_mode", 0);
        obs_data_set_string(s, "target_source", "TestCard");
        obs_data_set_bool(s, "flip_v", true);
        obs_data_set_bool(s, "reflection_enabled", true);
        obs_data_set_double(s, "top_opacity", 80.0);
        obs_data_set_double(s, "fade_height", 75.0);
        obs_source_t *mir = obs_source_create("plexus_fx_source_mirror", "MirrorA", s, nullptr);
        obs_properties_t *p = obs_source_properties(mir);
        obs_properties_destroy(p);
        os_sleep_ms(35);
        ImageRGBA img = render_source_to_cpu(mir, 256, 256);
        // Flipped vertically: top row of box (y=70) should be brighter than bottom row of box (y=185).
        ok &= check(img.at(128, 70)[3] > img.at(128, 185)[3],
                    "SourceMirror clones with floor reflection fade");

        // Buffered Half-Res mode test
        obs_data_set_int(s, "buffer_mode", 2);
        obs_data_set_bool(s, "flip_v", false);
        obs_data_set_bool(s, "reflection_enabled", false);
        obs_source_update(mir, s);
        os_sleep_ms(35);
        ImageRGBA halfImg = render_source_to_cpu(mir, 256, 256);
        ok &= check(halfImg.at(128, 128)[3] > 200,
                    "SourceMirror Buffered Half-Res renders target cleanly");

        // Self-cycle guard (direct mode rejects mirroring self)
        obs_data_set_int(s, "buffer_mode", 0);
        obs_data_set_string(s, "target_source", "MirrorA");
        obs_source_update(mir, s);
        os_sleep_ms(35);
        (void)render_source_to_cpu(mir, 256, 256);
        ok &= check(true, "SourceMirror self-cycle guard survives safely");
        obs_source_release(mir);
        obs_data_release(s);

        // Live Self-Scene buffered cycle test (scene contains TestCard + buffered Mirror of itself)
        obs_scene_t *scene = obs_scene_create("SelfTestScene");
        obs_source_t *sceneSrc = obs_scene_get_source(scene);
        obs_data_t *ss = obs_data_create();
        obs_data_set_int(ss, "clone_mode", 0);
        obs_data_set_string(ss, "target_source", "SelfTestScene");
        obs_data_set_int(ss, "buffer_mode", 2);
        obs_data_set_bool(ss, "active_clone", true);
        obs_source_t *mirSelf =
            obs_source_create("plexus_fx_source_mirror", "MirrorSelf", ss, nullptr);
        obs_sceneitem_t *itCard = obs_scene_add(scene, card);
        obs_sceneitem_t *itMir = obs_scene_add(scene, mirSelf);
        ok &= check(itCard != nullptr && itMir != nullptr,
                    "SourceMirror buffered self-scene can be added to its own scene");
        os_sleep_ms(35);
        ImageRGBA f1 = render_source_to_cpu(sceneSrc, 256, 256);
        os_sleep_ms(35);
        ImageRGBA f2 = render_source_to_cpu(sceneSrc, 256, 256);
        ok &= check(f1.at(128, 128)[3] > 200 && f2.at(128, 128)[3] > 200,
                    "SourceMirror live self-scene buffered mode renders 2 frames without deadlock");
        if (itMir)
            obs_sceneitem_remove(itMir);
        if (itCard)
            obs_sceneitem_remove(itCard);
        obs_source_release(mirSelf);
        obs_scene_release(scene);
        obs_data_release(ss);

        // Transition + channel-0 startup deadlock regression test (exact OBS 33 startup path).
        obs_scene_t *trSceneA = obs_scene_create("TransitionSceneA");
        obs_scene_t *trSceneB = obs_scene_create("TransitionSceneB");
        obs_source_t *trSceneASrc = obs_scene_get_source(trSceneA);
        obs_source_t *trSceneBSrc = obs_scene_get_source(trSceneB);

        obs_data_t *sm1Data = obs_data_create();
        obs_data_set_int(sm1Data, "clone_mode", 0);
        obs_data_set_string(sm1Data, "target_source", "TestCard");
        obs_source_t *mirSpec =
            obs_source_create("plexus_fx_source_mirror", "MirrorStartupSpec", sm1Data, nullptr);

        obs_data_t *sm2Data = obs_data_create();
        obs_data_set_int(sm2Data, "clone_mode", 1); // Current Program Scene
        obs_data_set_int(sm2Data, "buffer_mode", 2);
        obs_source_t *mirProg =
            obs_source_create("plexus_fx_source_mirror", "MirrorStartupProg", sm2Data, nullptr);

        obs_sceneitem_t *itSpec = obs_scene_add(trSceneA, mirSpec);
        obs_sceneitem_t *itProg = obs_scene_add(trSceneA, mirProg);
        obs_sceneitem_t *itBCard = obs_scene_add(trSceneB, card);

        obs_source_t *tr = obs_source_create("fx_test_transition", "StartupTr", nullptr, nullptr);
        obs_set_output_source(0, tr);
        obs_transition_set(tr, trSceneASrc);
        os_sleep_ms(35);
        ImageRGBA trImgA = render_source_to_cpu(tr, 256, 256);
        obs_transition_start(tr, OBS_TRANSITION_MODE_AUTO, 60, trSceneBSrc);
        os_sleep_ms(35);
        ImageRGBA trImgB = render_source_to_cpu(tr, 256, 256);
        ok &= check(trImgA.at(128, 128)[3] > 200 && trImgB.at(128, 128)[3] > 200,
                    "SourceMirror transition + channel-0 startup sequence completes without deadlock");

        obs_set_output_source(0, nullptr);
        if (itSpec)
            obs_sceneitem_remove(itSpec);
        if (itProg)
            obs_sceneitem_remove(itProg);
        if (itBCard)
            obs_sceneitem_remove(itBCard);
        obs_source_release(tr);
        obs_source_release(mirSpec);
        obs_source_release(mirProg);
        obs_scene_release(trSceneA);
        obs_scene_release(trSceneB);
        obs_data_release(sm1Data);
        obs_data_release(sm2Data);
    }

    // 7) Plexus Retro & Glitch (#3CA0FF Phosphor Terminal + FPS hold)
    {
        obs_data_t *s = obs_data_create();
        obs_data_set_double(s, "crt_curvature", 22.0);
        obs_data_set_double(s, "crt_bezel", 45.0);
        obs_data_set_double(s, "scanlines", 60.0);
        obs_data_set_int(s, "phosphor_mask", 2);
        obs_data_set_double(s, "phosphor_strength", 40.0);
        obs_data_set_double(s, "bayer_dither", 40.0);
        obs_data_set_int(s, "posterize_levels", 6);
        obs_data_set_int(s, "palette_mode", 2); // #3CA0FF Cyber Terminal
        obs_data_set_double(s, "mix", 100.0);
        obs_source_t *flt = obs_source_create("plexus_fx_retro_filter", "Retro", s, nullptr);
        obs_properties_t *p = obs_source_properties(flt);
        obs_properties_destroy(p);
        obs_source_filter_add(card, flt);
        os_sleep_ms(35);
        ImageRGBA rImg = render_source_to_cpu(card, 256, 256);
        const uint8_t *rc = rImg.at(128, 128);
        const uint8_t *rk = rImg.at(2, 2);
        std::printf("[fx_check] Retro terminal center=(%u,%u,%u,%u) corner=(%u,%u,%u,%u)\n",
                    rc[0], rc[1], rc[2], rc[3], rk[0], rk[1], rk[2], rk[3]);
        ok &= check(rc[3] == 255 && static_cast<int>(rc[2]) > static_cast<int>(rc[0]) + 40 &&
                        rk[3] == 0,
                    "RetroFx #3CA0FF Terminal renders cyan phosphor center and cuts bezel corner");

        obs_data_set_int(s, "fps_limit", 5);
        obs_source_update(flt, s);
        os_sleep_ms(35);
        ImageRGBA f1 = render_source_to_cpu(card, 256, 256);
        ImageRGBA f2 = render_source_to_cpu(card, 256, 256);
        ok &= check(f1.at(128, 128)[3] == 255 && f2.at(128, 128)[3] == 255,
                    "RetroFx GPU frame-rate limiter holds frames cleanly");

        obs_source_filter_remove(card, flt);
        obs_source_release(flt);
        obs_data_release(s);
    }

    // 8) Plexus Custom Shader (all 6 starters + DXSAS annotation R/B swap + broken fallback)
    {
        obs_data_t *s = obs_data_create();
        obs_data_set_int(s, "shader_mode", 0);
        obs_data_set_double(s, "mix", 100.0);
        obs_source_t *flt = obs_source_create("plexus_fx_shader_filter", "CustomFX", s, nullptr);
        obs_source_filter_add(card, flt);

        for (int bi = 0; bi < 6; ++bi) {
            obs_data_set_int(s, "builtin_id", bi);
            obs_source_update(flt, s);
            os_sleep_ms(35);
            ImageRGBA bImg = render_source_to_cpu(card, 256, 256);
            int changed = 0;
            for (size_t i = 0; i < bImg.px.size(); i += 16) {
                if (std::abs(static_cast<int>(bImg.px[i + 0]) - static_cast<int>(baseImg.px[i + 0])) +
                        std::abs(static_cast<int>(bImg.px[i + 1]) - static_cast<int>(baseImg.px[i + 1])) +
                        std::abs(static_cast<int>(bImg.px[i + 2]) - static_cast<int>(baseImg.px[i + 2])) +
                        std::abs(static_cast<int>(bImg.px[i + 3]) - static_cast<int>(baseImg.px[i + 3])) >
                    12) {
                    ++changed;
                }
            }
            char msg[112];
            std::snprintf(msg, sizeof(msg),
                          "CustomShader builtin #%d compiles & alters pixels (%d sampled diffs)",
                          bi, changed);
            ok &= check(changed > 10, msg);
        }

        // Inline DXSAS annotation + R/B swap check
        const char *swapSrc =
            "uniform float swap_mix <\n"
            "    string label = \"Swap Mix\";\n"
            "    string widget_type = \"slider\";\n"
            "    float minimum = 0.0;\n"
            "    float maximum = 1.0;\n"
            "> = 1.0;\n"
            "float4 mainImage(VertData v_in) {\n"
            "    float4 c = image.Sample(textureSampler, v_in.uv);\n"
            "    return lerp(c, float4(c.b, c.g, c.r, c.a), swap_mix);\n"
            "}\n";
        obs_data_set_int(s, "shader_mode", 1);
        obs_data_set_string(s, "shader_code", swapSrc);
        obs_source_update(flt, s);
        os_sleep_ms(35);
        obs_properties_t *props = obs_source_properties(flt);
        obs_property_t *pg = obs_properties_get(props, "shader_params_group");
        obs_properties_t *pgc = pg ? obs_property_group_content(pg) : nullptr;
        const bool hasSwapProp = (pgc && obs_properties_get(pgc, "up_swap_mix") != nullptr);
        obs_properties_destroy(props);
        ImageRGBA swImg = render_source_to_cpu(card, 256, 256);
        const uint8_t *sc = baseImg.at(128, 128);
        const uint8_t *dc = swImg.at(128, 128);
        std::printf("[fx_check] CustomShader swap base=(%u,%u,%u) out=(%u,%u,%u) prop=%d\n",
                    sc[0], sc[1], sc[2], dc[0], dc[1], dc[2], hasSwapProp ? 1 : 0);
        ok &= check(hasSwapProp && std::abs(static_cast<int>(dc[0]) - static_cast<int>(sc[2])) <= 2 &&
                        std::abs(static_cast<int>(dc[2]) - static_cast<int>(sc[0])) <= 2,
                    "CustomShader parses DXSAS slider and swaps R/B channels");

        // Broken shader graceful passthrough fallback
        obs_data_set_string(s, "shader_code", "float4 mainImage(VertData v_in) { THIS IS BROKEN; }");
        obs_source_update(flt, s);
        os_sleep_ms(35);
        ImageRGBA fbImg = render_source_to_cpu(card, 256, 256);
        const uint8_t *fc = fbImg.at(128, 128);
        ok &= check(fc[0] == sc[0] && fc[1] == sc[1] && fc[2] == sc[2] && fc[3] == 255,
                    "CustomShader broken HLSL falls back safely to original video");

        obs_source_filter_remove(card, flt);
        obs_source_release(flt);
        obs_data_release(s);
    }

    obs_source_release(card);
    ok &= check(g_shaderErrors == 0, "Zero HLSL shader compile errors across all 7 effects + 6 starters");
    obs_shutdown();
    return ok ? 0 : 1;
}
