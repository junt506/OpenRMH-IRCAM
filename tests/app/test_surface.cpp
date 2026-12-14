// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The 3D surface screen's model (surface design 2026-12-14): the original's mouse, menu options and data.
#include <memory>

#include <QStandardPaths>
#include <QTest>

#include "ircam/camera/synthetic_backend.h"
#include "ircam/live_pipeline.h"
#include "live_session.h"
#include "surface_model.h"

using ircam::app::LiveSession;
using ircam::app::SurfaceModel;

namespace {

bool openSynthetic(LiveSession& session) {
    ircam::cam::SyntheticP2Backend::Options o;
    o.realtime = true;
    auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
    const auto device = backend->enumerate().front();
    if (!session.open(std::move(backend), device)) return false;
    return QTest::qWaitFor([&] { return session.framesProcessed() >= 3; }, 5000);
}

}  // namespace

class TestSurface : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void defaultsAndOptions() {
        LiveSession session;
        SurfaceModel m(&session);
        QCOMPARE(m.polygonMode(), 2);  // Fill
        QCOMPARE(m.pointSize(), 1);
        QCOMPARE(m.lineSize(), 1);
        QCOMPARE(m.zScaleIndex(), 4);  // "-50% - Default"
        QCOMPARE(m.zScaleLabels().size(), 21);
        m.setPolygonMode(5);
        QCOMPARE(m.polygonMode(), 2);
        m.setPointSize(9);
        QCOMPARE(m.pointSize(), 1);
        m.setPointSize(3);
        QCOMPARE(m.pointSize(), 3);
        m.setZScaleIndex(17);
        QCOMPARE(m.maxZHeight(), 1.6f);
    }

    void mouseIsMappedToImagePixels() {  // RMH_OpenGL_TranslateOverlayPanelMouseX/YPosToTextureX/YPos
        LiveSession session;
        SurfaceModel m(&session);
        m.setPanelSize(1024, 768);  // 4 x the 256 x 192 image: 4 item pixels per image pixel
        m.press(Qt::LeftButton, 40, 80);  // (10, 20) in image pixels
        m.move(160, 280);                 // (40, 70)
        QCOMPARE(m.view().xAngle, 30.0f);
        QCOMPARE(m.view().yAngle, 50.0f);
        m.move(5000, 280);  // past the edge: clamped to 256
        QCOMPARE(m.view().xAngle, 246.0f);
        m.release();
        m.wheel(-30);  // a part of a notch (touchpad): nothing yet
        QCOMPARE(m.view().z, 0.0f);
        m.wheel(-30);
        m.wheel(-30);
        m.wheel(-30);  // a whole notch: one step of 25
        QCOMPARE(m.view().z, -25.0f);
    }

    void mouseAsTheOriginal() {  // TexturePanel_MouseDown / MouseMove / MouseWheel; ResetSurfacePlotView
        LiveSession session;
        SurfaceModel m(&session);
        m.setPanelSize(256, 192);  // 1:1
        m.press(Qt::LeftButton, 10, 20);
        m.move(40, 70);
        QCOMPARE(m.view().xAngle, 30.0f);
        QCOMPARE(m.view().yAngle, 50.0f);
        m.release();
        m.move(100, 100);  // no button: nothing
        QCOMPARE(m.view().xAngle, 30.0f);
        m.press(Qt::LeftButton, 50, 50);  // a new grab keeps the angle where it was
        m.move(55, 50);
        QCOMPARE(m.view().xAngle, 35.0f);
        m.release();
        m.press(Qt::MiddleButton, 20, 20);
        m.move(32, 12);  // inside the panel (pointers outside are clamped to its edges, as the original)
        QCOMPARE(m.view().x, 12.0f);
        QCOMPARE(m.view().y, -8.0f);
        m.release();
        m.press(Qt::RightButton, 5, 0);
        m.move(25, 99);
        QCOMPARE(m.view().yxAngle, 20.0f);
        m.release();
        m.wheel(-120);
        QCOMPARE(m.view().z, -25.0f);
        m.wheel(120);
        m.wheel(120);
        QCOMPARE(m.view().z, 25.0f);
        m.reset();
        QCOMPARE(m.view().xAngle, 0.0f);
        QCOMPARE(m.view().z, 0.0f);
        QCOMPARE(m.view().yxAngle, 0.0f);
    }

    void dataOnlyWhileActive() {
        LiveSession session;
        SurfaceModel m(&session);
        QVERIFY(openSynthetic(session));
        QTest::qWait(200);
        QCOMPARE(m.data().width, 0u);  // not shown: nothing copied
        m.setActive(true);
        const auto n = session.framesProcessed();
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() > n + 1, 3000);
        const auto d = m.data();
        QCOMPARE(d.width, 256u);
        QCOMPARE(d.height, 192u);
        QCOMPARE(d.rgb.size(), std::size_t(256 * 192 * 3));
        QCOMPARE(d.raw.size(), std::size_t(256 * 192));
        QCOMPARE(d.rawMax, float(session.pipeline()->camera()->Tmax_Tmp_Raw));
        session.close();
    }
};

QTEST_MAIN(TestSurface)
#include "test_surface.moc"
