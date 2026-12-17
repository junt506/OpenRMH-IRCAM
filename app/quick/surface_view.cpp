// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "surface_view.h"

#include <algorithm>

#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>
#include <QQuickOpenGLUtils>

namespace ircam::app {
namespace {

const char* kVertex = R"(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 colour;
layout(location = 2) in vec3 normal;
uniform mat4 mvp;
uniform float pointSize;
uniform float lit;  // Smooth Surface: lit by a light fixed to the surface (both faces), else as the original
out vec3 c;
void main() {
    float shade = 1.0;
    if (lit > 0.5) shade = 0.5 + 0.5 * abs(dot(normalize(normal), normalize(vec3(0.35, -0.45, 0.82))));
    c = colour * shade;
    gl_Position = mvp * vec4(position, 1.0);
    gl_PointSize = pointSize;
})";

const char* kFragment = R"(#version 330 core
in vec3 c;
out vec4 fragment;
void main() { fragment = vec4(c, 1.0); })";

class SurfaceRenderer final : public QQuickFramebufferObject::Renderer {
public:
    ~SurfaceRenderer() override {
        if (gl_ && vao_) {
            gl_->glDeleteVertexArrays(1, &vao_);
            gl_->glDeleteBuffers(1, &vbo_);
            gl_->glDeleteVertexArrays(1, &smoothVao_);
            gl_->glDeleteBuffers(1, &smoothVbo_);
            gl_->glDeleteBuffers(1, &ebo_);
            gl_->glDeleteProgram(program_);
        }
    }

    QOpenGLFramebufferObject* createFramebufferObject(const QSize& size) override {
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);  // the original's depth test
        fbSize_ = size;
        return new QOpenGLFramebufferObject(size, format);
    }

    void synchronize(QQuickFramebufferObject* item) override {
        auto* self = static_cast<SurfaceView*>(item);
        hover_ = self->hoverPoint();
        channel_ = self->pickChannel();
        counter_ = &self->pointsDrawn_;
        smoothFlag_ = &self->smoothDrawn_;
        SurfaceModel* m = self->model();
        itemSize_ = QSizeF(item->width(), item->height());
        if (!m) return;
        view_ = m->view();
        mode_ = m->polygonMode();
        pointSize_ = m->pointSize();
        lineSize_ = m->lineSize();
        const float z = m->maxZHeight();
        const SurfaceModel::Data& d = m->data();
        dataW_ = d.width;
        dataH_ = d.height;
        if (d.serial != serial_ || z != maxZ_ || itemSize_.height() != meshHeight_ || m->smooth() != smooth_) {
            serial_ = d.serial;
            maxZ_ = z;
            meshHeight_ = itemSize_.height();
            smooth_ = m->smooth();
            mesh_.clear();
            smoothMesh_.clear();
            if (d.width && smooth_) {
                smoothMesh_ = surfaceSmoothMesh(d.rgb.data(), d.raw.data(), d.width, d.height, d.rawMax, d.rawMin, float(meshHeight_), maxZ_);
                if (d.width != gridW_ || d.height != gridH_) {
                    indices_ = surfaceGridIndices(d.width, d.height);
                    gridW_ = d.width;
                    gridH_ = d.height;
                    indicesDirty_ = true;
                }
            } else if (d.width) {
                mesh_ = surfaceMesh(d.rgb.data(), d.raw.data(), d.width, d.height, d.rawMax, d.rawMin, float(meshHeight_), maxZ_);
            }
            meshDirty_ = true;
        }
    }

    void render() override {
        if (!gl_) {
            gl_ = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(QOpenGLContext::currentContext());
            if (gl_) init();
        }
        if (!gl_) return;
        gl_->glViewport(0, 0, fbSize_.width(), fbSize_.height());
        gl_->glClearColor(0.13725f, 0.13725f, 0.13725f, 1.0f);  // RMH_OpenGL_Init
        gl_->glClearDepth(1.0);
        gl_->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        const bool smoothReady = smooth_ && !smoothMesh_.empty() && !indices_.empty();
        if ((smoothReady || (!smooth_ && !mesh_.empty())) && program_ && itemSize_.width() > 0 && itemSize_.height() > 0) {
            if (meshDirty_) {
                if (smoothReady) {
                    gl_->glBindBuffer(GL_ARRAY_BUFFER, smoothVbo_);
                    gl_->glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(smoothMesh_.size() * sizeof(float)), smoothMesh_.data(), GL_DYNAMIC_DRAW);
                } else {
                    gl_->glBindBuffer(GL_ARRAY_BUFFER, vbo_);
                    gl_->glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh_.size() * sizeof(float)), mesh_.data(), GL_DYNAMIC_DRAW);
                }
                meshDirty_ = false;
            }
            if (smoothReady && indicesDirty_) {
                gl_->glBindVertexArray(smoothVao_);
                gl_->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
                gl_->glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(indices_.size() * sizeof(std::uint32_t)), indices_.data(), GL_STATIC_DRAW);
                gl_->glBindVertexArray(0);
                indicesDirty_ = false;
            }
            const auto mvp = surfaceMvp(float(itemSize_.width()), float(itemSize_.height()), view_);
            gl_->glEnable(GL_DEPTH_TEST);
            gl_->glDepthFunc(GL_LESS);
            gl_->glUseProgram(program_);
            gl_->glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, mvp.data());
            gl_->glUniform1f(litLocation_, smoothReady ? 1.0f : 0.0f);
            gl_->glBindVertexArray(smoothReady ? smoothVao_ : vao_);
            // RMH_OpenGL_SetSurfacePlotPolygonMode: points or lines at their sizes (within the driver's range), or fill.
            // Points: the vertices drawn as points (as polygon-mode points would draw them; some drivers ignore those),
            // at the size in device pixels (a HiDPI screen's 1-pixel points all but vanish).
            const GLsizei count = smoothReady ? GLsizei(smoothMesh_.size() / 9) : GLsizei(mesh_.size() / 6);
            if (mode_ == 0) {
                const float dpr = itemSize_.width() > 0 ? float(fbSize_.width() / itemSize_.width()) : 1.0f;
                gl_->glEnable(GL_PROGRAM_POINT_SIZE);
                gl_->glUniform1f(pointSizeLocation_, std::max(1.0f, float(pointSize_) * dpr));
                gl_->glDrawArrays(GL_POINTS, 0, count);
                gl_->glDisable(GL_PROGRAM_POINT_SIZE);
                if (counter_) counter_->store(int(count));
            } else {
                if (mode_ == 1) {
                    gl_->glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
                    GLfloat range[2] = {1.0f, 1.0f};
                    gl_->glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, range);
                    gl_->glLineWidth(std::clamp(float(lineSize_), range[0], range[1]));
                }
                if (smoothReady) gl_->glDrawElements(GL_TRIANGLES, GLsizei(indices_.size()), GL_UNSIGNED_INT, nullptr);
                else gl_->glDrawArrays(GL_TRIANGLES, 0, count);
                if (counter_) counter_->store(0);
            }
            if (smoothFlag_) smoothFlag_->store(smoothReady);
            pick(mvp);
            gl_->glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            gl_->glLineWidth(1.0f);
            gl_->glBindVertexArray(0);
            gl_->glUseProgram(0);
            gl_->glDisable(GL_DEPTH_TEST);
        } else {
            report(QPoint(-1, -1));
        }
        QQuickOpenGLUtils::resetOpenGLState();
    }

private:
    // The image pixel under the mouse: the depth there, back through the matrices (surfacePickPixel).
    void pick(const std::array<float, 16>& mvp) {
        QPoint found(-1, -1);
        if (hover_.x() >= 0 && hover_.y() >= 0 && itemSize_.width() > 0 && itemSize_.height() > 0) {
            const double sx = fbSize_.width() / itemSize_.width(), sy = fbSize_.height() / itemSize_.height();
            const int px = int(hover_.x() * sx), py = fbSize_.height() - 1 - int(hover_.y() * sy);  // GL rows go up
            if (px >= 0 && py >= 0 && px < fbSize_.width() && py < fbSize_.height()) {
                float depth = 1.0f;
                gl_->glReadPixels(px, py, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
                const float nx = (float(px) + 0.5f) / float(fbSize_.width()) * 2.0f - 1.0f;
                const float ny = (float(py) + 0.5f) / float(fbSize_.height()) * 2.0f - 1.0f;
                if (const auto p = surfacePickPixel(mvp, nx, ny, depth, dataW_, dataH_, float(meshHeight_))) found = QPoint((*p)[0], (*p)[1]);
            }
        }
        report(found);
    }
    void report(const QPoint& p) {
        if (p == reported_ || !channel_) return;
        std::lock_guard guard(channel_->lock);
        SurfaceView* item = channel_->item;
        if (!item) return;
        reported_ = p;
        QMetaObject::invokeMethod(item, [item, p] { item->setPickedPixel(p); }, Qt::QueuedConnection);
    }

    void init() {
        const auto shader = [&](GLenum type, const char* src) {
            const GLuint s = gl_->glCreateShader(type);
            gl_->glShaderSource(s, 1, &src, nullptr);
            gl_->glCompileShader(s);
            return s;
        };
        const GLuint vs = shader(GL_VERTEX_SHADER, kVertex), fs = shader(GL_FRAGMENT_SHADER, kFragment);
        program_ = gl_->glCreateProgram();
        gl_->glAttachShader(program_, vs);
        gl_->glAttachShader(program_, fs);
        gl_->glLinkProgram(program_);
        gl_->glDeleteShader(vs);
        gl_->glDeleteShader(fs);
        GLint ok = 0;
        gl_->glGetProgramiv(program_, GL_LINK_STATUS, &ok);
        if (!ok) {
            gl_->glDeleteProgram(program_);
            program_ = 0;
            return;
        }
        mvpLocation_ = gl_->glGetUniformLocation(program_, "mvp");
        pointSizeLocation_ = gl_->glGetUniformLocation(program_, "pointSize");
        litLocation_ = gl_->glGetUniformLocation(program_, "lit");
        gl_->glGenVertexArrays(1, &vao_);
        gl_->glGenBuffers(1, &vbo_);
        gl_->glBindVertexArray(vao_);
        gl_->glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        gl_->glEnableVertexAttribArray(0);
        gl_->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
        gl_->glEnableVertexAttribArray(1);
        gl_->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
        // Smooth Surface: x y z r g b nx ny nz per pixel, joined by an index buffer.
        gl_->glGenVertexArrays(1, &smoothVao_);
        gl_->glGenBuffers(1, &smoothVbo_);
        gl_->glGenBuffers(1, &ebo_);
        gl_->glBindVertexArray(smoothVao_);
        gl_->glBindBuffer(GL_ARRAY_BUFFER, smoothVbo_);
        gl_->glEnableVertexAttribArray(0);
        gl_->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), nullptr);
        gl_->glEnableVertexAttribArray(1);
        gl_->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
        gl_->glEnableVertexAttribArray(2);
        gl_->glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), reinterpret_cast<void*>(6 * sizeof(float)));
        gl_->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
        gl_->glBindVertexArray(0);
    }

    QOpenGLFunctions_3_3_Core* gl_ = nullptr;
    GLuint program_ = 0, vao_ = 0, vbo_ = 0;
    GLuint smoothVao_ = 0, smoothVbo_ = 0, ebo_ = 0;
    GLint mvpLocation_ = -1, pointSizeLocation_ = -1, litLocation_ = -1;
    std::atomic<int>* counter_ = nullptr;
    std::atomic<bool>* smoothFlag_ = nullptr;
    QPointF hover_{-1, -1};
    QPoint reported_{-2, -2};  // the last pick posted (none yet: a new renderer always posts its first)
    std::shared_ptr<SurfacePickChannel> channel_;
    unsigned dataW_ = 0, dataH_ = 0;
    bool smooth_ = true, indicesDirty_ = false;
    unsigned gridW_ = 0, gridH_ = 0;
    std::vector<float> smoothMesh_;
    std::vector<std::uint32_t> indices_;
    QSize fbSize_;
    QSizeF itemSize_;
    SurfaceViewState view_;
    int mode_ = 2, pointSize_ = 1, lineSize_ = 1;
    float maxZ_ = -1.0f;
    double meshHeight_ = -1.0;
    std::uint64_t serial_ = ~std::uint64_t(0);
    std::vector<float> mesh_;
    bool meshDirty_ = false;
};

}  // namespace

SurfaceView::SurfaceView(QQuickItem* parent) : QQuickFramebufferObject(parent) {
    channel_->item = this;
    // Drawn for GL's window (row 0 at the bottom); the scene graph shows a texture top-down. Without this the surface was
    // upside down, while the mouse, the read-out and the markers had it upright (2026-12-16).
    setMirrorVertically(true);
}

SurfaceView::~SurfaceView() {
    std::lock_guard guard(channel_->lock);
    channel_->item = nullptr;
}

QQuickFramebufferObject::Renderer* SurfaceView::createRenderer() const { return new SurfaceRenderer(); }

void SurfaceView::setHoverPoint(const QPointF& p) {
    if (p == hover_) return;
    hover_ = p;
    emit hoverPointChanged();
    update();  // draw (and pick) again, a frozen frame too
}

void SurfaceView::setPickedPixel(const QPoint& p) {
    if (p == picked_) return;
    picked_ = p;
    emit pickedPixelChanged();
}

void SurfaceView::setModel(SurfaceModel* model) {
    if (model_ == model) return;
    disconnect(updated_);
    model_ = model;
    if (model_) updated_ = connect(model_, &SurfaceModel::updated, this, [this] { update(); });
    emit modelChanged();
    update();
}

}  // namespace ircam::app
