// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The 3D surface screen's model (surface design 2026-12-14): the original's mouse, menu options and data.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

#include <QSignalSpy>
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

    // The read-out (2026-12-15): each frame's temperatures, kept with the frame the surface shows.
    void temperaturesMatchTheShownFrame() {
        LiveSession session;
        SurfaceModel m(&session);
        m.setActive(true);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        QTRY_VERIFY(m.data().width == 256u);
        m.setActive(false);
        m.setActive(true);  // the frozen frame again
        const ircam::LiveFrame* f = session.lastFrame();
        QVERIFY(std::abs(m.temperatureAt(f->maxX, f->maxY) - session.pipeline()->temperatureAt(f->maxX, f->maxY)) < 1e-3);
        QVERIFY(std::abs(m.temperatureAt(f->maxX, f->maxY) - f->maximum) < 0.01);
        QVERIFY(std::isnan(m.temperatureAt(-1, 0)));
        QVERIFY(std::isnan(m.temperatureAt(256, 0)));
        QVERIFY(m.readout(f->maxX, f->maxY).contains(session.unit()));
        QVERIFY(m.readout(-1, 0).isEmpty());
        QCOMPARE(m.shownHigh(), f->maximum);
        QCOMPARE(m.shownLow(), f->minimum);
        session.close();
    }

    // Hold Height Range (2026-12-15): the heights stop rescaling with each frame; low and high can be set; heights
    // then follow the temperature between them, clamped.
    void holdKeepsTheHeightRange() {
        LiveSession session;
        SurfaceModel m(&session);
        m.setActive(true);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        QTRY_VERIFY(m.data().width == 256u);
        const ircam::LiveFrame* f = session.lastFrame();
        QVERIFY(!m.holdRange());
        m.setHoldRange(true);
        QVERIFY(m.holdRange());
        QCOMPARE(m.heightLow(), f->minimum);
        QCOMPARE(m.heightHigh(), f->maximum);
        const double mid = (f->minimum + f->maximum) / 2;
        m.setHeightRange(mid - 0.5, mid + 0.5);
        QCOMPARE(m.shownLow(), mid - 0.5);
        QCOMPARE(m.shownHigh(), mid + 0.5);
        const auto d = m.data();
        QCOMPARE(d.rawMin, 0.0f);
        QCOMPARE(d.rawMax, 65535.0f);
        const std::size_t hot = std::size_t(f->maxY) * 256 + f->maxX, cold = std::size_t(f->minY) * 256 + f->minX;
        QCOMPARE(d.raw[hot], std::uint16_t(65535));  // clamped at the top
        QCOMPARE(d.raw[cold], std::uint16_t(0));
        m.setHeightRange(5.0, 5.0);  // never empty
        QVERIFY(m.heightHigh() > m.heightLow());
        m.setHoldRange(false);
        QCOMPARE(m.data().rawMax, float(session.pipeline()->camera()->Tmax_Tmp_Raw));  // the original's again
        session.close();
    }

    // Review (2026-12-15): a unit change while paused re-reads the frame, so no value shows under the other unit's symbol.
    void aPausedUnitChangeConverts() {
        LiveSession session;
        SurfaceModel m(&session);
        m.setActive(true);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        QTRY_VERIFY(m.data().width == 256u);
        const ircam::LiveFrame* f = session.lastFrame();
        const double celsius = m.temperatureAt(f->maxX, f->maxY);
        session.pipeline()->readTemperatures(1.8f, 32.0f);  // as the °F tool does, then the unit
        session.setUnit(QStringLiteral("°F"), 1.8f, 32.0f);
        QVERIFY(std::abs(m.temperatureAt(f->maxX, f->maxY) - (celsius * 1.8 + 32.0)) < 0.01);
        QVERIFY(std::abs(m.shownHigh() - f->maximum) < 1e-9);
        QVERIFY(m.readout(f->maxX, f->maxY).contains(QStringLiteral("°F")));
        session.close();
    }

    // The held range only signals when it changes (the fields would be rewritten each frame while typed into); other
    // state changes keep the hold; nonsense is refused.
    void theHeldRangeIsQuietAndKept() {
        LiveSession session;
        SurfaceModel m(&session);
        m.setActive(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY(m.data().width == 256u);
        m.setHoldRange(true);
        QSignalSpy held(&m, &SurfaceModel::heldRangeChanged);
        const auto n = session.framesProcessed();
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() > n + 3, 3000);
        QCOMPARE(held.count(), 0);
        session.setRunning(false);  // another state change
        QVERIFY(m.holdRange());
        m.setHeightRange(20.0, 30.0);
        QCOMPARE(held.count(), 1);
        m.setHeightRange(std::nan(""), 40.0);
        QCOMPARE(m.heightLow(), 20.0);
        QCOMPARE(m.heightHigh(), 30.0);
        session.close();
    }

    // Steady Surface (2026-12-15): heights averaged over recent frames; off by default; the read-out stays this frame's.
    void steadyAveragesTheHeights() {
        LiveSession session;
        SurfaceModel m(&session);
        QVERIFY(!m.steady());
        m.setActive(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY(m.data().width == 256u);
        m.setSteady(true);
        // A moving hand: after a while some pixel's height lags the frame's own value.
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
                                     const ircam::LiveFrame* f = session.lastFrame();
                                     const auto& d = m.data();
                                     for (std::size_t i = 0; i < d.raw.size(); i++)
                                         if (std::abs(int(d.raw[i]) - int(f->thermal[i])) > 64) return true;
                                     return false;
                                 }()),
                                 3000);
        const ircam::LiveFrame* f = session.lastFrame();
        QVERIFY(std::abs(m.temperatureAt(f->maxX, f->maxY) - f->maximum) < 0.01);  // the read-out: this frame
        // Paused: a held range starts the average over, so the heights are the frame's at once.
        session.setRunning(false);
        QTest::qWait(100);
        m.setHeightRange(f->minimum, f->maximum);
        const auto& d = m.data();
        const std::size_t hot = std::size_t(f->maxY) * 256 + f->maxX;
        QCOMPARE(d.raw[hot], std::uint16_t(65535));
        session.close();
    }

    // Review (2026-12-15): averaged heights stay inside the (averaged) height range, every frame.
    void steadyHeightsStayInTheirRange() {
        LiveSession session;
        SurfaceModel m(&session);
        m.setActive(true);
        m.setSteady(true);
        int frames = 0, outside = 0;
        QObject::connect(&session, &LiveSession::frameProcessed, &m, [&] {
            const auto& d = m.data();
            frames++;
            for (std::uint16_t v : d.raw)
                if (float(v) > d.rawMax + 1.0f || float(v) < d.rawMin - 1.0f) {
                    outside++;
                    break;
                }
        });
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(frames >= 40, 5000);
        QCOMPARE(outside, 0);
        QVERIFY(m.shownHigh() > m.shownLow());
        session.close();
    }

    // Review: the average belongs to consecutive frames; reopening the view, or the same frame again, shows the frame.
    void steadyStartsOverForAFrameShownAgain() {
        LiveSession session;
        SurfaceModel m(&session);
        m.setActive(true);
        m.setSteady(true);
        QVERIFY(openSynthetic(session));
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 20, 5000);
        session.setRunning(false);
        QTest::qWait(100);
        m.setActive(false);
        m.setActive(true);  // the 3D view again, the camera stopped
        const ircam::LiveFrame* f = session.lastFrame();
        const auto& d = m.data();
        for (std::size_t i = 0; i < d.raw.size(); i++)
            if (d.raw[i] != f->thermal[i]) QFAIL(qPrintable(QStringLiteral("pixel %1: %2, frame %3").arg(i).arg(d.raw[i]).arg(f->thermal[i])));
        const auto before = d.raw;
        session.pipeline()->readTemperatures(1.8f, 32.0f);
        session.setUnit(QStringLiteral("°F"), 1.8f, 32.0f);  // the same frame read again
        QVERIFY(m.data().raw == before);
        session.close();
    }

    // Save Surface As STL (2026-12-15): the surface as shown, 0.5 mm a pixel on a 2 mm base, the heights at the menu's
    // Z scale of the image's height.
    void stlIsTheShownSurface() {
        LiveSession session;
        SurfaceModel m(&session);
        QVERIFY(m.stl().isEmpty());  // nothing shown yet
        m.setActive(true);
        QVERIFY(openSynthetic(session));
        session.setRunning(false);
        QTRY_VERIFY(m.data().width == 256u);
        m.setSmooth(false);
        const QByteArray stl = m.stl();
        QVERIFY(stl.size() > 84);
        std::uint32_t count = 0;
        std::memcpy(&count, stl.constData() + 80, 4);
        QCOMPARE(count, std::uint32_t(4 * 255 * 191 + 4 * (255 + 191)));
        QCOMPARE(qsizetype(stl.size()), qsizetype(84 + qsizetype(count) * 50));
        float top = 0;
        for (std::uint32_t t = 0; t < count; t++) {
            float v[12];
            std::memcpy(v, stl.constData() + 84 + qsizetype(t) * 50, sizeof v);
            top = std::max({top, v[5], v[8], v[11]});
        }
        QVERIFY2(std::abs(top - (2.0f + 192 * 0.5f * m.maxZHeight())) < 0.01f, qPrintable(QString::number(top)));
        session.close();
    }

    // A jump (a seek in a recording) starts the steady average over: the frame is shown as it is at once.
    void steadyStartsOverAfterAJump() {
        LiveSession session;
        SurfaceModel m(&session);
        m.setActive(true);
        m.setSteady(true);
        QVERIFY(openSynthetic(session));
        const auto differs = [&] {
            const ircam::LiveFrame* f = session.lastFrame();
            const auto& d = m.data();
            for (std::size_t i = 0; i < d.raw.size(); i++)
                if (d.raw[i] != f->thermal[i]) return true;
            return false;
        };
        QTRY_VERIFY_WITH_TIMEOUT(session.framesProcessed() >= 10 && differs(), 5000);
        session.setRunning(false);
        QTest::qWait(50);
        QVERIFY(differs());  // averaged
        emit session.jumped();
        QVERIFY(!differs());  // the frame as it is
        session.close();
    }
};

QTEST_MAIN(TestSurface)
#include "test_surface.moc"
