// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live view histogram (histogram design 2026-12-14), on the synthetic P2.
#include <cmath>
#include <memory>
#include <numeric>

#include <QImage>
#include <QPainter>
#include <QStandardPaths>
#include <QTest>

#include "histogram_model.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/live_pipeline.h"
#include "live_session.h"
#include "measurement_model.h"
#include "status_log.h"

using ircam::app::HistogramModel;
using ircam::app::LiveSession;
using ircam::app::MeasurementModel;
using ircam::app::StatusLog;

namespace {

struct Rig {
    LiveSession session;
    StatusLog log;
    MeasurementModel model{&session, &log};
    HistogramModel histogram{&session, &model};
    bool start() {
        ircam::cam::SyntheticP2Backend::Options o;
        o.realtime = true;
        auto backend = std::make_unique<ircam::cam::SyntheticP2Backend>(o);
        const auto device = backend->enumerate().front();
        if (!session.open(std::move(backend), device)) return false;
        return QTest::qWaitFor([&] { return session.framesProcessed() >= 3; }, 5000);
    }
    void frames(int n = 3) {
        const auto start = session.framesProcessed();
        (void)QTest::qWaitFor([&] { return session.framesProcessed() >= start + std::uint64_t(n); }, 3000);
    }
    unsigned total() const {
        const auto c = histogram.counts();
        return std::accumulate(c.begin(), c.end(), 0u);
    }
};

}  // namespace

class TestHistogram : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void defaultsAndChoices() {
        Rig r;
        QVERIFY(!r.histogram.enabled());
        QCOMPARE(r.histogram.source(), 5);  // Live View Spectrum
        QCOMPARE(r.histogram.bins(), 256);
        QVERIFY(r.histogram.ranged());
        QVERIFY(!r.histogram.dual());
        QCOMPARE(r.histogram.binChoices(), QVariantList({512, 256, 128, 64, 32, 16, 8, 4}));
        const QVariantList sources = r.histogram.sources();
        QCOMPARE(sources.size(), 17);
        QCOMPARE(sources[0].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Line 1 Spectrum"));
        QCOMPARE(sources[5].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("ROI 1 Area"));
        QCOMPARE(sources[5].toMap().value(QStringLiteral("tag")).toInt(), 10);
        QCOMPARE(sources[15].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Zoom Window"));
        QCOMPARE(sources[15].toMap().value(QStringLiteral("tag")).toInt(), 6);
        QCOMPARE(sources[16].toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Live View Spectrum"));
        r.histogram.setBins(100);
        QCOMPARE(r.histogram.bins(), 256);
        r.histogram.setSource(8);  // not a tag
        QCOMPARE(r.histogram.source(), 5);
    }

    void liveViewAutoCountsTheFrame() {
        Rig r;
        QVERIFY(r.start());
        r.frames();
        QCOMPARE(r.total(), 0u);  // off: nothing computed
        r.histogram.setEnabled(true);
        r.frames();
        r.session.setRunning(false);
        QTest::qWait(100);
        QCOMPARE(int(r.histogram.counts().size()), 256);
        const unsigned pixels = 256u * 192u;
        QVERIFY(r.total() > pixels * 9 / 10 && r.total() <= pixels);  // the frame between its raw max and min
        r.session.close();
    }

    void manualModesUseTheirRange() {
        Rig r;
        QVERIFY(r.start());
        r.histogram.setEnabled(true);
        r.frames();
        r.session.setRunning(false);
        QTest::qWait(100);
        const unsigned autoTotal = r.total();
        auto& s = r.session.settings();
        const auto* f = r.session.lastFrame();
        s.range = ircam::ColorBarModel::RangeFlags{true, false, false};  // Manual: the lower half (the background, not the hot spot)
        s.manualMax = (f->maximum + f->minimum) / 2;
        s.manualMin = f->minimum - 1.0;
        r.session.setRunning(true);
        r.frames();
        r.session.setRunning(false);
        QTest::qWait(100);
        QVERIFY2(r.total() > 0 && r.total() < autoTotal,  // only the pixels within the manual range
                 qPrintable(QStringLiteral("%1 of %2; bar %3..%4; frame %5..%6").arg(r.total()).arg(autoTotal)
                                .arg(r.session.pipeline()->colorBar().maxRange()).arg(r.session.pipeline()->colorBar().minRange())
                                .arg(r.session.lastFrame()->maximum).arg(r.session.lastFrame()->minimum)));
        r.session.close();
    }

    void roiAndLineSources() {
        Rig r;
        QVERIFY(r.start());
        r.histogram.setEnabled(true);
        r.histogram.setSource(10);  // ROI 1: none yet
        r.frames();
        QCOMPARE(r.total(), 0u);
        QCOMPARE(r.model.add(2), 0);  // ROI 1
        r.frames();
        r.session.setRunning(false);
        QTest::qWait(100);
        const QRectF rect = r.model.roi(0).value(QStringLiteral("rect")).toRectF();
        QVERIFY(r.total() > 0 && r.total() <= unsigned(std::round(rect.width()) * std::round(rect.height())));
        r.session.setRunning(true);
        r.histogram.setSource(0);  // Line 1: none yet
        r.frames();
        QCOMPARE(r.total(), 0u);
        QCOMPARE(r.model.add(1), 0);
        r.frames();
        QVERIFY(r.total() > 0);
        r.session.close();
    }

    void paintsTheOriginalLook() {
        Rig r;
        QVERIFY(r.start());
        r.histogram.setEnabled(true);
        r.histogram.setBins(4);
        r.frames();
        r.session.setRunning(false);
        QTest::qWait(100);
        QImage img(100, 400, QImage::Format_RGB32);
        img.fill(Qt::magenta);
        QPainter p(&img);
        r.histogram.paint(p, QSizeF(100, 400));
        p.end();
        QCOMPARE(img.pixelColor(2, 5), QColor(35, 35, 35));     // background (above Y0 = 22)
        QCOMPARE(img.pixelColor(88, 200), QColor(0, 0, 0));      // the reference line at X0 = width - 12
        QCOMPARE(img.pixelColor(95, 200), QColor(35, 35, 35));   // right of it
        // Row 0 (the top quarter) is the highest bin, coloured from the palette's hot end (not inverted).
        const QColor top = img.pixelColor(87, 22 + 89 / 2);
        QVERIFY(top != QColor(35, 35, 35));
        const auto* pal = r.session.lastFrame()->livePalette;
        QVERIFY(pal);
        const int p0 = 16384 / 4 - 1, at = 16383 - p0;
        const auto to8 = [](unsigned v) { return int((v * 255 + 32767) / 65535); };  // glColor3f(v / 65535)
        QVERIFY(std::abs(top.red() - to8(pal->rgb[0][at])) <= 1 && std::abs(top.green() - to8(pal->rgb[1][at])) <= 1 &&
                std::abs(top.blue() - to8(pal->rgb[2][at])) <= 1);
        r.session.close();
    }
};

QTEST_MAIN(TestHistogram)
#include "test_histogram.moc"
