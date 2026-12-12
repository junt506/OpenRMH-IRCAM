// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "ircam/render/thermal_renderer.h"

#include <algorithm>

#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>

#include "ircam/palettes.h"

namespace ircam::render {
namespace {

constexpr int kPaletteSide = 128;  // 16384 entries as a 128x128 texture: GL 3.3 only guarantees 1024-wide textures

const char* kVertex = R"(#version 330 core
out vec2 uv;
void main() {
    // One triangle covering the viewport; uv runs 0..1 over the visible part (y up, as GL).
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Shared lookup: 14-bit index -> palette texel, inversion as the legacy code does it (16383 - value).
const char* kLookup = R"(
uniform usampler2D gray;
uniform usampler2D palette;
uniform usampler2D dualPalette;
uniform bool invert;
uniform bool dualEnabled;
uniform bool dualInvert;
uniform uint dualStart;   // y0 * W + x0
uniform uint dualWidth;   // <= W
uniform uint dualHeight;
uvec3 fetchPalette(usampler2D p, uint g, bool inv) {
    uint i = min(g, 16383u);
    if (inv) i = 16383u - i;
    return texelFetch(p, ivec2(int(i & 127u), int(i >> 7)), 0).rgb;
}
// The legacy overlay box, on the flattened index of source pixel p.
bool inDualBox(ivec2 p) {
    if (!dualEnabled) return false;
    // Width 0: the legacy stop index start + 0 - 1 wraps to 0xFFFFFFFF when the box starts at index 0, so the whole
    // frame takes the dual palette; anywhere else nothing does (D31).
    if (dualWidth == 0u) return dualStart == 0u && dualHeight > 0u;
    uint w = uint(textureSize(gray, 0).x);
    uint j = uint(p.y) * w + uint(p.x);
    if (j < dualStart) return false;
    uint d = j - dualStart;
    return d / w < dualHeight && d % w < dualWidth;
}
uvec3 lookupAt(uint g, ivec2 p) {
    return inDualBox(p) ? fetchPalette(dualPalette, g, dualInvert) : fetchPalette(palette, g, invert);
}
)";

const char* kExactFragment = R"(
in vec2 uv;
out uvec4 color;
void main() {
    ivec2 size = textureSize(gray, 0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    p.y = size.y - 1 - p.y;  // row 0 of the frame at the top
    color = uvec4(lookupAt(texelFetch(gray, p, 0).r, p), 65535u);
}
)";

const char* kInterpolate = R"(
in vec2 uv;
uniform int upscale;  // 0 nearest, 1 bilinear, 2 bicubic (Catmull-Rom), 3 Lanczos-3 -- all on the grayscale field
uniform int rotation; // LiveViewRotationDegrees: 0, 90 (the image's top edge on the left), 180, 270
uniform vec4 window;  // the source window (u0, v0, u1, v1) in the frame, row 0 at the top
// The frame position (0..1, row 0 at the top) shown at view position s (0..1, row 0 at the top).
vec2 framePosition(vec2 s) {
    vec2 q = s;
    if (rotation == 90) q = vec2(1.0 - s.y, s.x);
    else if (rotation == 180) q = vec2(1.0 - s.x, 1.0 - s.y);
    else if (rotation == 270) q = vec2(s.y, 1.0 - s.x);
    return window.xy + q * (window.zw - window.xy);
}
const float PI = 3.14159265358979;
float sampleGray(ivec2 p, ivec2 size) { return float(texelFetch(gray, clamp(p, ivec2(0), size - 1), 0).r); }
float catmullRom(float x) {
    x = abs(x);
    if (x < 1.0) return 1.5 * x * x * x - 2.5 * x * x + 1.0;
    if (x < 2.0) return -0.5 * x * x * x + 2.5 * x * x - 4.0 * x + 2.0;
    return 0.0;
}
float lanczos3(float x) {
    x = abs(x);
    if (x < 1e-6) return 1.0;
    if (x >= 3.0) return 0.0;
    float px = PI * x;
    return 3.0 * sin(px) * sin(px / 3.0) / (px * px);
}
// Separable filter of radius r around texel-space position t; weights normalised (exact at sample centres).
float filtered(vec2 t, ivec2 size, int radius, bool lanczos) {
    vec2 c = t - 0.5;
    ivec2 i0 = ivec2(floor(c));
    vec2 f = c - floor(c);
    float sum = 0.0, wsum = 0.0;
    for (int j = 1 - radius; j <= radius; j++) {
        float wy = lanczos ? lanczos3(float(j) - f.y) : catmullRom(float(j) - f.y);
        for (int i = 1 - radius; i <= radius; i++) {
            float wx = lanczos ? lanczos3(float(i) - f.x) : catmullRom(float(i) - f.x);
            sum += wx * wy * sampleGray(i0 + ivec2(i, j), size);
            wsum += wx * wy;
        }
    }
    return sum / wsum;
}
uint interpolatedGray(out ivec2 nearest) {
    ivec2 size = textureSize(gray, 0);
    vec2 t = framePosition(vec2(uv.x, 1.0 - uv.y)) * vec2(size);  // texel space, row 0 at the top
    nearest = clamp(ivec2(floor(t)), ivec2(0), size - 1);  // decides the dual-box membership
    float v;
    if (upscale == 0) {
        v = sampleGray(ivec2(floor(t)), size);
    } else if (upscale == 1) {
        vec2 c = t - 0.5;
        ivec2 i0 = ivec2(floor(c));  // neighbours from the unclamped position, so edges repeat the edge pixel
        vec2 f = clamp(c - floor(c), 0.0, 1.0);
        v = mix(mix(sampleGray(i0, size), sampleGray(i0 + ivec2(1, 0), size), f.x),
                mix(sampleGray(i0 + ivec2(0, 1), size), sampleGray(i0 + ivec2(1, 1), size), f.x), f.y);
    } else {
        v = filtered(t, size, upscale == 2 ? 2 : 3, upscale == 3);
    }
    return uint(clamp(round(v), 0.0, 16383.0));
}
)";

const char* kDisplayFragment = R"(
out vec4 color;
void main() {
    ivec2 p;
    uint g = interpolatedGray(p);
    color = vec4(vec3(lookupAt(g, p)) / 65535.0, 1.0);
}
)";

const char* kGrayFragment = R"(
out uvec4 color;
void main() {
    ivec2 p;
    color = uvec4(interpolatedGray(p), 0u, 0u, 1u);
}
)";

}  // namespace

struct ThermalRenderer::Impl {
    QOpenGLFunctions_3_3_Core* gl = nullptr;
    GLuint vao = 0, grayTex = 0, paletteTex = 0, dualTex = 0, exactProgram = 0, displayProgram = 0, grayProgram = 0;
    bool dualEnabled = false, dualInvert = false;
    unsigned dualX = 0, dualY = 0, dualW = 0, dualH = 0;
    std::uint32_t w = 0, h = 0;
    int paletteIndex = -1;
    int rotation = 0;
    float window[4] = {0.0f, 0.0f, 1.0f, 1.0f};

    GLuint compile(GLenum type, const std::string& source, std::string* error) {
        GLuint s = gl->glCreateShader(type);
        const char* src = source.c_str();
        gl->glShaderSource(s, 1, &src, nullptr);
        gl->glCompileShader(s);
        GLint ok = 0;
        gl->glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048] = {};
            gl->glGetShaderInfoLog(s, sizeof log, nullptr, log);
            if (error) *error = std::string("shader: ") + log;
            gl->glDeleteShader(s);
            return 0;
        }
        return s;
    }
    GLuint link(const std::string& fragment, std::string* error) {
        const GLuint v = compile(GL_VERTEX_SHADER, kVertex, error);
        const GLuint f = compile(GL_FRAGMENT_SHADER, "#version 330 core\n" + std::string(kLookup) + fragment, error);
        if (!v || !f) return 0;
        GLuint p = gl->glCreateProgram();
        gl->glAttachShader(p, v);
        gl->glAttachShader(p, f);
        gl->glLinkProgram(p);
        gl->glDeleteShader(v);
        gl->glDeleteShader(f);
        GLint ok = 0;
        gl->glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[2048] = {};
            gl->glGetProgramInfoLog(p, sizeof log, nullptr, log);
            if (error) *error = std::string("link: ") + log;
            gl->glDeleteProgram(p);
            return 0;
        }
        gl->glUseProgram(p);
        gl->glUniform1i(gl->glGetUniformLocation(p, "gray"), 0);
        gl->glUniform1i(gl->glGetUniformLocation(p, "palette"), 1);
        gl->glUniform1i(gl->glGetUniformLocation(p, "dualPalette"), 2);
        return p;
    }
    static GLuint newIntegerTexture(QOpenGLFunctions_3_3_Core* gl) {
        GLuint t = 0;
        gl->glGenTextures(1, &t);
        gl->glBindTexture(GL_TEXTURE_2D, t);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);  // integer textures cannot filter
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return t;
    }
    void bindInputs(GLuint program, bool invert) {
        gl->glUseProgram(program);
        gl->glUniform1i(gl->glGetUniformLocation(program, "invert"), invert ? 1 : 0);
        gl->glActiveTexture(GL_TEXTURE0);
        gl->glBindTexture(GL_TEXTURE_2D, grayTex);
        gl->glActiveTexture(GL_TEXTURE1);
        gl->glBindTexture(GL_TEXTURE_2D, paletteTex);
        gl->glActiveTexture(GL_TEXTURE2);
        gl->glBindTexture(GL_TEXTURE_2D, dualTex);
        const unsigned width = w ? std::min(dualW, w) : 0;
        gl->glUniform1i(gl->glGetUniformLocation(program, "dualEnabled"), dualEnabled && w ? 1 : 0);
        gl->glUniform1i(gl->glGetUniformLocation(program, "dualInvert"), dualInvert ? 1 : 0);
        gl->glUniform1ui(gl->glGetUniformLocation(program, "dualStart"), dualY * w + dualX);
        gl->glUniform1ui(gl->glGetUniformLocation(program, "dualWidth"), width);
        gl->glUniform1ui(gl->glGetUniformLocation(program, "dualHeight"), dualH);
        gl->glUniform1i(gl->glGetUniformLocation(program, "rotation"), rotation);  // absent (-1) in the exact program
        gl->glUniform4f(gl->glGetUniformLocation(program, "window"), window[0], window[1], window[2], window[3]);
        gl->glActiveTexture(GL_TEXTURE0);
        gl->glBindVertexArray(vao);
    }
    // Leave the context as found, for whoever paints next (QPainter's GL engine).
    void unbindInputs() {
        gl->glBindVertexArray(0);
        for (GLenum unit : {GL_TEXTURE2, GL_TEXTURE1, GL_TEXTURE0}) {
            gl->glActiveTexture(unit);
            gl->glBindTexture(GL_TEXTURE_2D, 0);
        }
        gl->glUseProgram(0);
    }
};

ThermalRenderer::ThermalRenderer() : d_(std::make_unique<Impl>()) {}
ThermalRenderer::~ThermalRenderer() = default;

bool ThermalRenderer::initialize(std::string* error) {
    QOpenGLContext* ctx = QOpenGLContext::currentContext();
    if (!ctx) {
        if (error) *error = "no current OpenGL context";
        return false;
    }
    d_->gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(ctx);
    if (!d_->gl || !d_->gl->initializeOpenGLFunctions()) {
        if (error) *error = "OpenGL 3.3 functions unavailable";
        d_->gl = nullptr;
        return false;
    }
    auto* gl = d_->gl;
    d_->exactProgram = d_->link(kExactFragment, error);
    d_->displayProgram = d_->exactProgram ? d_->link(std::string(kInterpolate) + kDisplayFragment, error) : 0;
    d_->grayProgram = d_->displayProgram ? d_->link(std::string(kInterpolate) + kGrayFragment, error) : 0;
    if (!d_->exactProgram || !d_->displayProgram || !d_->grayProgram) {
        release();
        return false;
    }
    gl->glGenVertexArrays(1, &d_->vao);
    d_->grayTex = Impl::newIntegerTexture(gl);
    d_->paletteTex = Impl::newIntegerTexture(gl);
    d_->dualTex = Impl::newIntegerTexture(gl);
    if (!setPalette(kDefaultLivePalette) || !setDualPalette(nullptr)) {
        if (error) *error = "palette upload failed";
        release();
        return false;
    }
    return true;
}

void ThermalRenderer::release() {
    if (!d_->gl) return;
    auto* gl = d_->gl;
    if (d_->exactProgram) gl->glDeleteProgram(d_->exactProgram);
    if (d_->displayProgram) gl->glDeleteProgram(d_->displayProgram);
    if (d_->grayProgram) gl->glDeleteProgram(d_->grayProgram);
    if (d_->vao) gl->glDeleteVertexArrays(1, &d_->vao);
    const GLuint textures[] = {d_->grayTex, d_->paletteTex, d_->dualTex};
    gl->glDeleteTextures(3, textures);
    *d_ = Impl{};
}

bool ThermalRenderer::initialized() const { return d_->gl && d_->exactProgram && d_->displayProgram && d_->grayProgram; }

namespace {
bool uploadPalette(QOpenGLFunctions_3_3_Core* gl, GLuint texture, const std::uint16_t* r, const std::uint16_t* g, const std::uint16_t* b) {
    std::vector<std::uint16_t> rgba(std::size_t(kPaletteEntries) * 4);
    for (int i = 0; i < kPaletteEntries; i++) {
        rgba[std::size_t(i) * 4 + 0] = r[i];
        rgba[std::size_t(i) * 4 + 1] = g[i];
        rgba[std::size_t(i) * 4 + 2] = b[i];
        rgba[std::size_t(i) * 4 + 3] = 65535;
    }
    gl->glBindTexture(GL_TEXTURE_2D, texture);
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16UI, kPaletteSide, kPaletteSide, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, rgba.data());
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);  // the default, which Qt's own uploads (glyph cache) rely on
    gl->glBindTexture(GL_TEXTURE_2D, 0);
    return gl->glGetError() == GL_NO_ERROR;
}
}  // namespace

bool ThermalRenderer::setPalette(int index) {
    if (!d_->gl) return false;
    const PaletteView p = ircam::palette(index);
    if (!p.r) return false;
    if (!uploadPalette(d_->gl, d_->paletteTex, p.r, p.g, p.b)) return false;
    d_->paletteIndex = index;
    return true;
}

bool ThermalRenderer::setPaletteTable(const unsigned short (*rgb)[16384]) {
    if (!d_->gl || !rgb) return false;
    d_->paletteIndex = -1;
    return uploadPalette(d_->gl, d_->paletteTex, rgb[0], rgb[1], rgb[2]);
}

bool ThermalRenderer::setDualPalette(const unsigned short (*rgb)[16384]) {
    if (!d_->gl) return false;
    if (!rgb) {  // a placeholder until a dual palette is set: the default dual palette
        const PaletteView p = ircam::palette(kDefaultDualPalette);
        return uploadPalette(d_->gl, d_->dualTex, p.r, p.g, p.b);
    }
    return uploadPalette(d_->gl, d_->dualTex, rgb[0], rgb[1], rgb[2]);
}

void ThermalRenderer::setDualBox(bool enabled, unsigned x, unsigned y, unsigned width, unsigned height, bool invert) {
    d_->dualEnabled = enabled;
    d_->dualX = x;
    d_->dualY = y;
    d_->dualW = width;
    d_->dualH = height;
    d_->dualInvert = invert;
}

int ThermalRenderer::palette() const { return d_->paletteIndex; }

void ThermalRenderer::uploadGray(const std::uint16_t* gray, std::uint32_t width, std::uint32_t height) {
    if (!d_->gl || !gray || width == 0 || height == 0) return;
    auto* gl = d_->gl;
    gl->glBindTexture(GL_TEXTURE_2D, d_->grayTex);
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    if (width != d_->w || height != d_->h) {
        gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_R16UI, GLsizei(width), GLsizei(height), 0, GL_RED_INTEGER, GL_UNSIGNED_SHORT, gray);
        d_->w = width;
        d_->h = height;
    } else {
        gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GLsizei(width), GLsizei(height), GL_RED_INTEGER, GL_UNSIGNED_SHORT, gray);
    }
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl->glBindTexture(GL_TEXTURE_2D, 0);
}

std::uint32_t ThermalRenderer::width() const { return d_->w; }
std::uint32_t ThermalRenderer::height() const { return d_->h; }

void ThermalRenderer::setView(int rotationDegrees, float u0, float v0, float u1, float v1) {
    const bool quarter = rotationDegrees == 90 || rotationDegrees == 180 || rotationDegrees == 270;
    d_->rotation = quarter ? rotationDegrees : 0;
    d_->window[0] = u0;
    d_->window[1] = v0;
    d_->window[2] = u1;
    d_->window[3] = v1;
}

void ThermalRenderer::draw(int viewportWidth, int viewportHeight, bool invert, Upscale upscale) {
    draw(0, 0, viewportWidth, viewportHeight, invert, upscale);
}

void ThermalRenderer::draw(int x, int y, int viewportWidth, int viewportHeight, bool invert, Upscale upscale) {
    if (!initialized() || d_->w == 0) return;
    auto* gl = d_->gl;
    d_->bindInputs(d_->displayProgram, invert);
    gl->glUniform1i(gl->glGetUniformLocation(d_->displayProgram, "upscale"), static_cast<int>(upscale));
    // The image replaces what is there: a QPainter overlay drawn in the previous paint leaves blending (and possibly
    // scissoring) on, which would mix the image with the clear colour.
    gl->glDisable(GL_BLEND);
    gl->glDisable(GL_SCISSOR_TEST);
    gl->glDisable(GL_DEPTH_TEST);
    gl->glDisable(GL_STENCIL_TEST);
    gl->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl->glViewport(x, y, viewportWidth, viewportHeight);
    gl->glDrawArrays(GL_TRIANGLES, 0, 3);
    d_->unbindInputs();
}

std::vector<std::uint16_t> ThermalRenderer::renderGray(int viewportWidth, int viewportHeight, Upscale upscale) {
    std::vector<std::uint16_t> out;
    if (!initialized() || d_->w == 0 || viewportWidth <= 0 || viewportHeight <= 0) return out;
    auto* gl = d_->gl;
    GLint previousFbo = 0, previousViewport[4] = {};
    gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
    gl->glGetIntegerv(GL_VIEWPORT, previousViewport);
    GLuint fbo = 0, target = 0;
    gl->glGenTextures(1, &target);
    gl->glBindTexture(GL_TEXTURE_2D, target);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16UI, viewportWidth, viewportHeight, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, nullptr);
    gl->glGenFramebuffers(1, &fbo);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        d_->bindInputs(d_->grayProgram, false);
        gl->glUniform1i(gl->glGetUniformLocation(d_->grayProgram, "upscale"), static_cast<int>(upscale));
        gl->glViewport(0, 0, viewportWidth, viewportHeight);
        gl->glDrawArrays(GL_TRIANGLES, 0, 3);
        std::vector<std::uint16_t> rgba(std::size_t(viewportWidth) * viewportHeight * 4);
        gl->glPixelStorei(GL_PACK_ALIGNMENT, 2);
        gl->glReadPixels(0, 0, viewportWidth, viewportHeight, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, rgba.data());
        gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);
        if (gl->glGetError() == GL_NO_ERROR) {
            out.resize(std::size_t(viewportWidth) * viewportHeight);
            for (int y = 0; y < viewportHeight; y++)  // GL row 0 is the bottom of the view
                for (int x = 0; x < viewportWidth; x++)
                    out[std::size_t(y) * viewportWidth + x] = rgba[(std::size_t(viewportHeight - 1 - y) * viewportWidth + x) * 4];
        }
    }
    d_->unbindInputs();
    gl->glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFbo));
    gl->glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
    gl->glDeleteFramebuffers(1, &fbo);
    gl->glDeleteTextures(1, &target);
    return out;
}

std::vector<std::uint16_t> ThermalRenderer::renderExact(bool invert) {
    std::vector<std::uint16_t> out;
    if (!initialized() || d_->w == 0) return out;
    auto* gl = d_->gl;
    GLint previousFbo = 0, previousViewport[4] = {};
    gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
    gl->glGetIntegerv(GL_VIEWPORT, previousViewport);
    GLuint fbo = 0, target = 0;
    gl->glGenTextures(1, &target);
    gl->glBindTexture(GL_TEXTURE_2D, target);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16UI, GLsizei(d_->w), GLsizei(d_->h), 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, nullptr);
    gl->glGenFramebuffers(1, &fbo);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        d_->bindInputs(d_->exactProgram, invert);
        gl->glViewport(0, 0, GLsizei(d_->w), GLsizei(d_->h));
        gl->glDrawArrays(GL_TRIANGLES, 0, 3);
        std::vector<std::uint16_t> rgba(std::size_t(d_->w) * d_->h * 4);
        gl->glPixelStorei(GL_PACK_ALIGNMENT, 2);
        gl->glReadPixels(0, 0, GLsizei(d_->w), GLsizei(d_->h), GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, rgba.data());
        gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);
        if (gl->glGetError() == GL_NO_ERROR) {
            // GL row 0 is the bottom; the shader already flipped, so framebuffer row y holds frame row h-1-y.
            out.resize(std::size_t(d_->w) * d_->h * 3);
            for (std::uint32_t y = 0; y < d_->h; y++) {
                const std::size_t src = std::size_t(d_->h - 1 - y) * d_->w * 4, dst = std::size_t(y) * d_->w * 3;
                for (std::uint32_t x = 0; x < d_->w; x++)
                    for (int c = 0; c < 3; c++) out[dst + x * 3 + c] = rgba[src + x * 4 + c];
            }
        }
    }
    d_->unbindInputs();
    gl->glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFbo));
    gl->glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
    gl->glDeleteFramebuffers(1, &fbo);
    gl->glDeleteTextures(1, &target);
    return out;
}

}  // namespace ircam::render
