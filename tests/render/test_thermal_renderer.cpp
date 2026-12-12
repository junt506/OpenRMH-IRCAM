// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The GPU palette path against the author's CPU routine, offscreen (handover Phase 3 "Verify": readback within
// ±0 LSB at 16 bits for nearest sampling). Without an OpenGL context the tests are skipped, unless
// IRCAM_REQUIRE_GL is set (CI sets it, so a broken GL setup fails there instead of passing silently).

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <random>
#include <vector>

#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>
#include <QSurfaceFormat>

#include "doctest.h"
#include <RMH_ImageProcessing_Core.h>

#include "ircam/palettes.h"
#include "ircam/render/thermal_renderer.h"

using ircam::render::ThermalRenderer;
using ircam::render::Upscale;

namespace {

struct Gl {
    std::unique_ptr<QGuiApplication> app;
    std::unique_ptr<QOffscreenSurface> surface;
    std::unique_ptr<QOpenGLContext> context;
    bool ok = false;

    Gl() {
        static int argc = 1;
        static char name[] = "ircam_render_tests";
        static char* argv[] = {name, nullptr};
        QSurfaceFormat f;
        f.setVersion(3, 3);
        f.setProfile(QSurfaceFormat::CoreProfile);
        QSurfaceFormat::setDefaultFormat(f);
        if (!QGuiApplication::instance()) app = std::make_unique<QGuiApplication>(argc, argv);
        surface = std::make_unique<QOffscreenSurface>();
        surface->setFormat(f);
        surface->create();
        context = std::make_unique<QOpenGLContext>();
        context->setFormat(f);
        ok = context->create() && context->makeCurrent(surface.get());
    }
    static Gl& get() {
        static Gl gl;
        return gl;
    }
};

// Returns false (and skips or fails) when no context is available.
bool haveGl() {
    if (Gl::get().ok) return true;
    if (qEnvironmentVariableIsSet("IRCAM_REQUIRE_GL")) FAIL("no OpenGL 3.3 context (IRCAM_REQUIRE_GL is set)");
    MESSAGE("no OpenGL 3.3 context here: renderer tests skipped");
    return false;
}

// The CPU reference: the author's routine, with the palette in its [3][16384] layout.
std::vector<std::uint16_t> cpuMap(std::vector<std::uint16_t> gray, std::uint32_t w, std::uint32_t h, int paletteIndex, bool invert) {
    static unsigned short table[3][16384];
    const auto p = ircam::palette(paletteIndex);
    for (int i = 0; i < 16384; i++) {
        table[0][i] = p.r[i];
        table[1][i] = p.g[i];
        table[2][i] = p.b[i];
    }
    std::vector<std::uint16_t> out(std::size_t(w) * h * 3);
    RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(gray.data(), w, h, table, invert, out.data());
    return out;
}

std::vector<std::uint16_t> testFrame(std::uint32_t w, std::uint32_t h) {
    std::vector<std::uint16_t> g(std::size_t(w) * h);
    std::mt19937 rng(20261209);
    std::uniform_int_distribution<int> any(0, 16383);
    for (auto& v : g) v = static_cast<std::uint16_t>(any(rng));
    for (std::uint32_t x = 0; x < w; x++) g[x] = static_cast<std::uint16_t>((x * 16383u) / (w - 1));  // a full ramp in row 0
    g[0] = 0;
    g.back() = 16383;
    return g;
}

}  // namespace

TEST_CASE("renderer: GPU palette output is bit-exact to the CPU routine for all 52 palettes") {
    if (!haveGl()) return;
    ThermalRenderer r;
    std::string error;
    REQUIRE_MESSAGE(r.initialize(&error), error);
    const std::uint32_t w = 256, h = 192;  // the P2's thermal image
    const auto gray = testFrame(w, h);
    r.uploadGray(gray.data(), w, h);
    CHECK(r.width() == w);
    CHECK(r.height() == h);
    for (int p = 0; p < ircam::kPaletteCount; p++) {
        REQUIRE(r.setPalette(p));
        for (bool invert : {false, true}) {
            CAPTURE(p);
            CAPTURE(invert);
            const auto gpu = r.renderExact(invert);
            REQUIRE(gpu.size() == std::size_t(w) * h * 3);
            const auto cpu = cpuMap(gray, w, h, p, invert);
            std::size_t diffs = 0;
            for (std::size_t i = 0; i < cpu.size(); i++) diffs += gpu[i] != cpu[i];
            CHECK(diffs == 0);
        }
    }
    r.release();
}

TEST_CASE("renderer: frame size changes, palette errors and values above 14 bits") {
    if (!haveGl()) return;
    ThermalRenderer r;
    REQUIRE(r.initialize());
    CHECK(r.palette() == ircam::kDefaultLivePalette);
    CHECK_FALSE(r.setPalette(-1));
    CHECK_FALSE(r.setPalette(ircam::kPaletteCount));
    CHECK(r.renderExact(false).empty());  // nothing uploaded yet

    const std::vector<std::uint16_t> small = {0, 100, 16383, 20000, 65535, 8191};  // 3x2; >16383 is clamped
    r.uploadGray(small.data(), 3, 2);
    const auto out = r.renderExact(false);
    REQUIRE(out.size() == 18);
    const auto p = ircam::palette(ircam::kDefaultLivePalette);
    const int expectIndex[] = {0, 100, 16383, 16383, 16383, 8191};
    for (int i = 0; i < 6; i++) {
        CAPTURE(i);
        CHECK(out[std::size_t(i) * 3 + 0] == p.r[expectIndex[i]]);
        CHECK(out[std::size_t(i) * 3 + 1] == p.g[expectIndex[i]]);
        CHECK(out[std::size_t(i) * 3 + 2] == p.b[expectIndex[i]]);
    }
    const auto again = testFrame(256, 192);
    r.uploadGray(again.data(), 256, 192);  // back to the P2 size
    CHECK(r.renderExact(false) == cpuMap(again, 256, 192, ircam::kDefaultLivePalette, false));
    r.release();
}

TEST_CASE("renderer: the display path shows the same colours at 8 bits, nearest and bilinear") {
    if (!haveGl()) return;
    auto* gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(QOpenGLContext::currentContext());
    REQUIRE(gl);
    REQUIRE(gl->initializeOpenGLFunctions());
    ThermalRenderer r;
    REQUIRE(r.initialize());
    const std::uint32_t w = 4, h = 2, scale = 9;  // 36x18 viewport: odd, so screen-pixel centres land on source-pixel centres
    const std::vector<std::uint16_t> gray = {0, 4000, 8000, 12000, 16383, 2000, 6000, 10000};
    r.uploadGray(gray.data(), w, h);

    GLuint fbo = 0, tex = 0;
    gl->glGenTextures(1, &tex);
    gl->glBindTexture(GL_TEXTURE_2D, tex);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w * scale, h * scale, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl->glGenFramebuffers(1, &fbo);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    REQUIRE(gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);

    const auto p = ircam::palette(ircam::kDefaultLivePalette);
    for (Upscale mode : {Upscale::Nearest, Upscale::Bilinear}) {
        r.draw(int(w * scale), int(h * scale), false, mode);
        std::vector<std::uint8_t> px(std::size_t(w) * scale * h * scale * 4);
        gl->glReadPixels(0, 0, GLsizei(w * scale), GLsizei(h * scale), GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (std::uint32_t y = 0; y < h; y++)
            for (std::uint32_t x = 0; x < w; x++) {
                // The centre of each source pixel: bilinear equals nearest there. GL row 0 is the bottom.
                const std::uint32_t vx = x * scale + scale / 2, vy = (h - 1 - y) * scale + scale / 2;
                const std::uint8_t* c = &px[(std::size_t(vy) * w * scale + vx) * 4];
                const int i = gray[std::size_t(y) * w + x];
                CAPTURE(x);
                CAPTURE(y);
                CAPTURE(int(mode));
                CAPTURE(int(c[0]));
                CAPTURE(int(c[1]));
                CAPTURE(int(c[2]));
                CHECK(std::abs(int(c[0]) - (p.r[i] * 255 + 32767) / 65535) <= 1);
                CHECK(std::abs(int(c[1]) - (p.g[i] * 255 + 32767) / 65535) <= 1);
                CHECK(std::abs(int(c[2]) - (p.b[i] * 255 + 32767) / 65535) <= 1);
            }
    }
    gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    gl->glDeleteFramebuffers(1, &fbo);
    gl->glDeleteTextures(1, &tex);
    r.release();
}

TEST_CASE("upscalers: every mode passes through the samples and keeps flat areas flat") {
    if (!haveGl()) return;
    ThermalRenderer r;
    REQUIRE(r.initialize());
    const std::uint32_t w = 8, h = 6, scale = 9;  // odd scale: view-pixel centres land on source-pixel centres
    std::vector<std::uint16_t> gray(std::size_t(w) * h);
    std::mt19937 rng(7);
    for (auto& v : gray) v = static_cast<std::uint16_t>(std::uniform_int_distribution<int>(0, 16383)(rng));
    r.uploadGray(gray.data(), w, h);
    for (Upscale mode : {Upscale::Nearest, Upscale::Bilinear, Upscale::Bicubic, Upscale::Lanczos3}) {
        CAPTURE(int(mode));
        const auto out = r.renderGray(int(w * scale), int(h * scale), mode);
        REQUIRE(out.size() == std::size_t(w) * scale * h * scale);
        for (std::uint32_t y = 0; y < h; y++)
            for (std::uint32_t x = 0; x < w; x++)
                CHECK(std::abs(int(out[std::size_t(y * scale + scale / 2) * w * scale + x * scale + scale / 2]) -
                               int(gray[std::size_t(y) * w + x])) <= 1);
    }
    const std::vector<std::uint16_t> flat(std::size_t(w) * h, 9000);
    r.uploadGray(flat.data(), w, h);
    for (Upscale mode : {Upscale::Bilinear, Upscale::Bicubic, Upscale::Lanczos3}) {
        const auto out = r.renderGray(37, 23, mode);  // a non-integer scale
        for (std::uint16_t v : out) CHECK(v == 9000);
    }
    r.release();
}

TEST_CASE("upscalers: ramps, and ringing kept inside the 14-bit range") {
    if (!haveGl()) return;
    ThermalRenderer r;
    REQUIRE(r.initialize());
    const std::uint32_t w = 16, h = 4, scale = 8;
    std::vector<std::uint16_t> ramp(std::size_t(w) * h);
    for (std::uint32_t y = 0; y < h; y++)
        for (std::uint32_t x = 0; x < w; x++) ramp[std::size_t(y) * w + x] = static_cast<std::uint16_t>(1000 + 700 * x);
    r.uploadGray(ramp.data(), w, h);
    for (Upscale mode : {Upscale::Bilinear, Upscale::Bicubic, Upscale::Lanczos3}) {
        CAPTURE(int(mode));
        const auto out = r.renderGray(int(w * scale), int(h * scale), mode);
        // Away from the edges (3 source pixels: Lanczos' reach), the ramp is linear in view x.
        for (std::uint32_t vx = 3 * scale; vx < (w - 3) * scale; vx++) {
            const double sx = (vx + 0.5) / scale - 0.5;  // source-space position of this view pixel
            const double expect = 1000 + 700 * sx;
            const int tol = mode == Upscale::Lanczos3 ? 20 : 1;  // Lanczos only approximates linear functions
            CAPTURE(vx);
            CHECK(std::abs(int(out[vx]) - int(std::lround(expect))) <= tol);
        }
    }
    std::vector<std::uint16_t> step(std::size_t(w) * h, 0);
    for (std::uint32_t y = 0; y < h; y++)
        for (std::uint32_t x = w / 2; x < w; x++) step[std::size_t(y) * w + x] = 16383;
    r.uploadGray(step.data(), w, h);
    for (Upscale mode : {Upscale::Bicubic, Upscale::Lanczos3}) {
        const auto out = r.renderGray(int(w * scale), int(h * scale), mode);
        for (std::uint16_t v : out) CHECK(v <= 16383);  // the overshoot is clamped, never wrapped
    }
    r.release();
}

TEST_CASE("renderer: formatted palette tables and the dual box are bit-exact to the legacy overlay routine") {
    if (!haveGl()) return;
    ThermalRenderer r;
    REQUIRE(r.initialize());
    const std::uint32_t w = 256, h = 192;
    const auto gray = testFrame(w, h);
    r.uploadGray(gray.data(), w, h);
    // Two arbitrary tables (random, so a mix-up between them cannot pass).
    static unsigned short live[3][16384], dual[3][16384];
    std::mt19937 rng(42);
    for (auto* t : {&live, &dual})
        for (auto& row : *t)
            for (auto& v : row) v = static_cast<unsigned short>(rng());
    REQUIRE(r.setPaletteTable(live));
    CHECK(r.palette() == -1);
    REQUIRE(r.setDualPalette(dual));

    struct Box { unsigned x, y, w, h; };
    const Box boxes[] = {{40, 30, 64, 48}, {230, 100, 60, 10}, {0, 0, 0, 20}, {10, 180, 20, 40}};  // inside, wraps, empty, off the bottom
    for (const Box& b : boxes)
        for (bool invLive : {false, true})
            for (bool invDual : {false, true}) {
                CAPTURE(b.x);
                CAPTURE(b.w);
                CAPTURE(invLive);
                CAPTURE(invDual);
                r.setDualBox(true, b.x, b.y, b.w, b.h, invDual);
                const auto gpu = r.renderExact(invLive);
                std::vector<std::uint16_t> cpu(std::size_t(w) * h * 3);
                auto in = gray;
                RMH_ImageProcessing_ApplyOverlayedPaletteToGrayScaleImageData(in.data(), cpu.data(), w, h, live, dual, invLive, invDual,
                                                                              b.x, b.y, b.w, b.h);
                std::size_t diffs = 0;
                for (std::size_t i = 0; i < cpu.size(); i++) diffs += gpu[i] != cpu[i];
                CHECK(diffs == 0);
            }
    r.setDualBox(false, 40, 30, 64, 48, false);  // off: the live table everywhere
    std::vector<std::uint16_t> cpu(std::size_t(w) * h * 3);
    auto in = gray;
    RMH_ImageProcessing_ApplyColorPaletteToGrayscaleImageData(in.data(), w, h, live, false, cpu.data());
    CHECK(r.renderExact(false) == cpu);
    r.release();
}

TEST_CASE("renderer: leaves the GL state as Qt's painter expects it") {
    // QPainter draws the overlay labels after the renderer in the same context. A pixel-store alignment left at 2 garbled
    // its glyph uploads; a bound VAO, program or texture can break its draws.
    if (!haveGl()) return;
    auto* gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(QOpenGLContext::currentContext());
    REQUIRE(gl);
    REQUIRE(gl->initializeOpenGLFunctions());
    ThermalRenderer r;
    REQUIRE(r.initialize());
    const std::vector<std::uint16_t> gray = testFrame(7, 3);  // odd width: rows not 4-byte aligned
    r.uploadGray(gray.data(), 7, 3);
    REQUIRE(r.setPalette(3));
    (void)r.renderExact(false);
    (void)r.renderGray(14, 6, Upscale::Nearest);
    r.draw(2, 3, 20, 10, false, Upscale::Bilinear);
    auto get = [&](GLenum name) {
        GLint v = -1;
        gl->glGetIntegerv(name, &v);
        return v;
    };
    CHECK(get(GL_UNPACK_ALIGNMENT) == 4);
    CHECK(get(GL_PACK_ALIGNMENT) == 4);
    CHECK(get(GL_VERTEX_ARRAY_BINDING) == 0);
    CHECK(get(GL_CURRENT_PROGRAM) == 0);
    CHECK(get(GL_ACTIVE_TEXTURE) == GL_TEXTURE0);
    CHECK(get(GL_TEXTURE_BINDING_2D) == 0);
    GLint viewport[4] = {};
    gl->glGetIntegerv(GL_VIEWPORT, viewport);
    CHECK(viewport[0] == 2);  // draw(x, y, ...) places the viewport; the readbacks restore it
    CHECK(viewport[1] == 3);
    (void)r.renderExact(false);
    gl->glGetIntegerv(GL_VIEWPORT, viewport);
    CHECK(viewport[2] == 20);
    CHECK(get(GL_CURRENT_PROGRAM) == 0);
}

TEST_CASE("renderer: rotation turns the view like LiveViewRotationDegrees (90 = top edge on the left)") {
    if (!haveGl()) return;
    ThermalRenderer r;
    REQUIRE(r.initialize());
    const int W = 4, H = 3;
    std::vector<std::uint16_t> in(std::size_t(W) * H);
    for (int i = 0; i < W * H; i++) in[std::size_t(i)] = static_cast<std::uint16_t>(1000 * (i + 1));
    auto at = [&](int row, int col) { return in[std::size_t(row) * W + col]; };
    r.uploadGray(in.data(), W, H);
    r.setView(90, 0.0f, 0.0f, 1.0f, 1.0f);
    auto out = r.renderGray(H, W, Upscale::Nearest);  // H wide, W tall
    REQUIRE(out.size() == std::size_t(W) * H);
    for (int y = 0; y < W; y++)
        for (int x = 0; x < H; x++) CHECK(out[std::size_t(y) * H + x] == at(x, W - 1 - y));
    r.setView(180, 0.0f, 0.0f, 1.0f, 1.0f);
    out = r.renderGray(W, H, Upscale::Nearest);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) CHECK(out[std::size_t(y) * W + x] == at(H - 1 - y, W - 1 - x));
    r.setView(270, 0.0f, 0.0f, 1.0f, 1.0f);
    out = r.renderGray(H, W, Upscale::Nearest);
    for (int y = 0; y < W; y++)
        for (int x = 0; x < H; x++) CHECK(out[std::size_t(y) * H + x] == at(H - 1 - x, y));
    r.setView(45, 0.0f, 0.0f, 1.0f, 1.0f);  // not a quarter turn: as 0
    out = r.renderGray(W, H, Upscale::Nearest);
    CHECK(out == in);
    r.release();
}

TEST_CASE("renderer: a source window shows that region of the frame") {
    if (!haveGl()) return;
    ThermalRenderer r;
    REQUIRE(r.initialize());
    const int W = 8, H = 6;
    const auto in = testFrame(W, H);
    r.uploadGray(in.data(), W, H);
    r.setView(0, 0.25f, 0.0f, 0.75f, 0.5f);  // columns 2..5, rows 0..2
    const auto out = r.renderGray(4, 3, Upscale::Nearest);
    REQUIRE(out.size() == 12u);
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 4; x++) CHECK(out[std::size_t(y) * 4 + x] == in[std::size_t(y) * W + 2 + x]);
    r.release();
}

TEST_CASE("renderer: the exact path ignores the view") {
    if (!haveGl()) return;
    ThermalRenderer r;
    REQUIRE(r.initialize());
    const std::uint32_t W = 16, H = 12;
    const auto in = testFrame(W, H);
    REQUIRE(r.setPalette(3));
    r.uploadGray(in.data(), W, H);
    const auto plain = r.renderExact(false);
    r.setView(90, 0.25f, 0.25f, 0.5f, 0.5f);
    CHECK(r.renderExact(false) == plain);
    CHECK(plain == cpuMap(in, W, H, 3, false));
    r.release();
}
