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
uniform bool invert;
uvec3 lookup(uint g) {
    uint i = min(g, 16383u);
    if (invert) i = 16383u - i;
    return texelFetch(palette, ivec2(int(i & 127u), int(i >> 7)), 0).rgb;
}
)";

const char* kExactFragment = R"(
in vec2 uv;
out uvec4 color;
void main() {
    ivec2 size = textureSize(gray, 0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    p.y = size.y - 1 - p.y;  // row 0 of the frame at the top
    color = uvec4(lookup(texelFetch(gray, p, 0).r), 65535u);
}
)";

const char* kDisplayFragment = R"(
in vec2 uv;
out vec4 color;
uniform int upscale;  // 0 nearest, 1 bilinear (on the grayscale field)
void main() {
    ivec2 size = textureSize(gray, 0);
    vec2 t = vec2(uv.x, 1.0 - uv.y) * vec2(size);  // texel space, row 0 at the top
    uint g;
    if (upscale == 0) {
        ivec2 p = clamp(ivec2(floor(t)), ivec2(0), size - 1);
        g = texelFetch(gray, p, 0).r;
    } else {
        vec2 c = t - 0.5;
        ivec2 i0 = ivec2(floor(c));  // neighbours from the unclamped position, so edges repeat the edge pixel
        ivec2 p0 = clamp(i0, ivec2(0), size - 1);
        ivec2 p1 = clamp(i0 + 1, ivec2(0), size - 1);
        vec2 f = clamp(c - floor(c), 0.0, 1.0);
        float a = float(texelFetch(gray, p0, 0).r), b = float(texelFetch(gray, ivec2(p1.x, p0.y), 0).r);
        float c0 = float(texelFetch(gray, ivec2(p0.x, p1.y), 0).r), d = float(texelFetch(gray, p1, 0).r);
        g = uint(round(mix(mix(a, b, f.x), mix(c0, d, f.x), f.y)));
    }
    color = vec4(vec3(lookup(g)) / 65535.0, 1.0);
}
)";

}  // namespace

struct ThermalRenderer::Impl {
    QOpenGLFunctions_3_3_Core* gl = nullptr;
    GLuint vao = 0, grayTex = 0, paletteTex = 0, exactProgram = 0, displayProgram = 0;
    std::uint32_t w = 0, h = 0;
    int paletteIndex = -1;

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
        gl->glBindVertexArray(vao);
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
    d_->displayProgram = d_->exactProgram ? d_->link(kDisplayFragment, error) : 0;
    if (!d_->exactProgram || !d_->displayProgram) {
        release();
        return false;
    }
    gl->glGenVertexArrays(1, &d_->vao);
    d_->grayTex = Impl::newIntegerTexture(gl);
    d_->paletteTex = Impl::newIntegerTexture(gl);
    if (!setPalette(kDefaultLivePalette)) {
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
    if (d_->vao) gl->glDeleteVertexArrays(1, &d_->vao);
    const GLuint textures[] = {d_->grayTex, d_->paletteTex};
    gl->glDeleteTextures(2, textures);
    *d_ = Impl{};
}

bool ThermalRenderer::initialized() const { return d_->gl && d_->exactProgram && d_->displayProgram; }

bool ThermalRenderer::setPalette(int index) {
    if (!d_->gl) return false;
    const PaletteView p = ircam::palette(index);
    if (!p.r) return false;
    std::vector<std::uint16_t> rgba(std::size_t(kPaletteEntries) * 4);
    for (int i = 0; i < kPaletteEntries; i++) {
        rgba[std::size_t(i) * 4 + 0] = p.r[i];
        rgba[std::size_t(i) * 4 + 1] = p.g[i];
        rgba[std::size_t(i) * 4 + 2] = p.b[i];
        rgba[std::size_t(i) * 4 + 3] = 65535;
    }
    auto* gl = d_->gl;
    gl->glBindTexture(GL_TEXTURE_2D, d_->paletteTex);
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16UI, kPaletteSide, kPaletteSide, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, rgba.data());
    d_->paletteIndex = index;
    return gl->glGetError() == GL_NO_ERROR;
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
}

std::uint32_t ThermalRenderer::width() const { return d_->w; }
std::uint32_t ThermalRenderer::height() const { return d_->h; }

void ThermalRenderer::draw(int viewportWidth, int viewportHeight, bool invert, Upscale upscale) {
    if (!initialized() || d_->w == 0) return;
    auto* gl = d_->gl;
    d_->bindInputs(d_->displayProgram, invert);
    gl->glUniform1i(gl->glGetUniformLocation(d_->displayProgram, "upscale"), upscale == Upscale::Nearest ? 0 : 1);
    gl->glViewport(0, 0, viewportWidth, viewportHeight);
    gl->glDrawArrays(GL_TRIANGLES, 0, 3);
}

std::vector<std::uint16_t> ThermalRenderer::renderExact(bool invert) {
    std::vector<std::uint16_t> out;
    if (!initialized() || d_->w == 0) return out;
    auto* gl = d_->gl;
    GLint previousFbo = 0;
    gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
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
    gl->glBindFramebuffer(GL_FRAMEBUFFER, GLuint(previousFbo));
    gl->glDeleteFramebuffers(1, &fbo);
    gl->glDeleteTextures(1, &target);
    return out;
}

}  // namespace ircam::render
