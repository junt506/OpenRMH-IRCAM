// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "session_store.h"

#include <QDir>
#include <QFile>
#include <QCoreApplication>
#include <QSettings>

#include "ircam/session.h"

#include "live_session.h"
#include "measurement_model.h"
#include "status_log.h"

namespace ircam::app {
namespace {

// The measurement colours and the label background (session indexes 39-72) and the port's classic-colours switch.
const char* const kMeasurementProperties[] = {"labelBackground", "labelColour", "labelBackgroundColour", "maxColour",
                                              "minColour",       "centreColour", "roiSelected",           "roiPassive",
                                              "spotSelected",    "spotPassive",  "lineSelected",          "linePassive",
                                              "classicColours"};

struct LegacyLine {
    QString text;
    StatusType type;
};
QList<LegacyLine>& legacyLines() {  // the import's messages, written by the next load()
    static QList<LegacyLine> lines;
    return lines;
}

QColor colour(const Rgb8& c) { return QColor(c.r, c.g, c.b); }

}  // namespace

void SessionStore::importLegacy(const QString& documentsDir) {
    QSettings s;
    if (s.value(QStringLiteral("session/saved"), false).toBool()) return;  // the port's own settings win
    QFile f(QDir(documentsDir).filePath(QString::fromLatin1(kSessionFileName.data(), qsizetype(kSessionFileName.size()))));
    if (!f.open(QIODevice::ReadOnly)) return;  // load() says "No Session Configuration File Found!"
    const QByteArray text = f.readAll();
    const SessionLoadResult r = loadSession(std::string_view(text.constData(), std::size_t(text.size())));
    auto& lines = legacyLines();
    lines = {{QStringLiteral("Session Configuration File Found."), StatusType::Normal},
             {QStringLiteral("Loading Last Session Configuration..."), StatusType::Normal}};
    if (r.status == SessionLoadStatus::LengthError) {
        lines << LegacyLine{QStringLiteral("Session Configuration File Is Empty Or Length Error!"), StatusType::Normal};
        return;
    }
    const Session& v = r.session;  // FormatError: the fields before the bad line, the defaults after (as the original)
    const auto put = [&](const char* key, const QVariant& value) { s.setValue(QString::fromLatin1(key), value); };
    put("session/livePalette", int(v.paletteIndex));
    put("session/dualPalette", int(v.dualPaletteIndex));
    put("session/fixedAspect", v.fixedAspectRatio);
    put("session/ultraResolution", v.ultraResolution);
    put("session/enhancedRes", v.enhancedResolution);
    put("session/adaptFullPaletteRange", v.adaptFullColorBarPaletteRange);
    put("session/labelBackground", v.labelBackground);
    put("session/labelColour", colour(v.labelColor));
    put("session/labelBackgroundColour", colour(v.labelBackgroundColor));
    put("session/maxColour", colour(v.maxCrosshairColor));
    put("session/minColour", colour(v.minCrosshairColor));
    put("session/centreColour", colour(v.centerCrosshairColor));
    put("session/roiSelected", colour(v.roiSelectedColor));
    put("session/roiPassive", colour(v.roiPassiveColor));
    put("session/spotSelected", colour(v.spotSelectedColor));
    put("session/spotPassive", colour(v.spotPassiveColor));
    put("session/lineSelected", colour(v.lineSelectedColor));
    put("session/linePassive", colour(v.linePassiveColor));
    if (!v.snapshotPath.empty()) put("captures/snapshotFolder", QString::fromStdString(v.snapshotPath));
    if (!v.recordingPath.empty()) put("captures/recordingFolder", QString::fromStdString(v.recordingPath));
    if (!v.loggingPath.empty()) put("logging/folder", QString::fromStdString(v.loggingPath));
    put("captures/csvDelimiter", int(v.fullFrameCsvDelimiter));
    put("logging/delimiter", int(v.dataLoggingCsvDelimiter));
    put("captures/recordingFps", int(v.recordingFrameRate));
    put("help/driverNoticeDismissed", v.popUpDontShow);  // the pop-up's "Dont Show This Message Again"
    for (std::size_t i = 0; i < kPlotDataSets; i++)
        s.setValue(QStringLiteral("logging/set%1/color").arg(i), colour(v.plotLineColors[i]));
    put("session/saved", true);
    lines << (r.status == SessionLoadStatus::Ok ? LegacyLine{QStringLiteral("Session Configuration Set."), StatusType::Normal}
                                                : LegacyLine{QStringLiteral("Session Configuration File Format Error! "), StatusType::Error});
}

SessionStore::SessionStore(LiveSession* session, MeasurementModel* measurements, StatusLog* log, QObject* parent)
    : QObject(parent), session_(session), measurements_(measurements), log_(log) {
    connect(session_, &LiveSession::stateChanged, this, &SessionStore::saveIfChanged);
    if (measurements_) connect(measurements_, &MeasurementModel::changed, this, &SessionStore::saveIfChanged);
}

QVariantMap SessionStore::current() const {
    QVariantMap m;
    m[QStringLiteral("livePalette")] = session_->livePalette();
    m[QStringLiteral("dualPalette")] = session_->dualPalette();
    m[QStringLiteral("fixedAspect")] = session_->fixedAspect();
    m[QStringLiteral("ultraResolution")] = session_->ultraResolution();  // [78] UltraResolutionEnableFlag
    m[QStringLiteral("enhancedRes")] = session_->upscale() != render::Upscale::Nearest;  // EnhancedResEnableFlag
    m[QStringLiteral("smoothUpscaleMode")] = session_->smoothUpscaleMode();  // the port's smoothing method
    m[QStringLiteral("radiometricModel")] = session_->radiometricModel();    // the port's temperature model (ADR-045)
    m[QStringLiteral("adaptFullPaletteRange")] = session_->settings().adaptFullPaletteRange;
    if (measurements_)
        for (const char* name : kMeasurementProperties) m[QString::fromLatin1(name)] = measurements_->property(name);
    return m;
}

void SessionStore::save() const {
    const QVariantMap m = current();
    QSettings s;
    for (auto it = m.begin(); it != m.end(); ++it) s.setValue(QStringLiteral("session/") + it.key(), it.value());
    s.setValue(QStringLiteral("session/saved"), true);
    saved_ = m;
}

// The measurements signal every frame (their readings): only a changed setting is written.
void SessionStore::saveIfChanged() {
    if (!loaded_) return;
    if (current() != saved_) save();
}

void SessionStore::apply(const QSettings& s) {
    const auto value = [&](const char* key) { return s.value(QStringLiteral("session/") + QLatin1String(key)); };
    const auto integer = [&](const char* key, auto set) {  // a non-number is ignored (not 0)
        bool ok = false;
        const int v = value(key).toInt(&ok);
        if (value(key).isValid() && ok) set(v);
    };
    integer("livePalette", [&](int v) { session_->setLivePalette(v); });  // out of range: ignored by the setter
    integer("dualPalette", [&](int v) { session_->setDualPalette(v); });
    integer("smoothUpscaleMode", [&](int v) { if (v >= 0 && v <= 3) session_->setSmoothUpscaleMode(v); });
    if (value("fixedAspect").isValid()) session_->setFixedAspect(value("fixedAspect").toBool());
    if (value("radiometricModel").isValid()) session_->setRadiometricModel(value("radiometricModel").toBool());
    if (value("ultraResolution").isValid()) session_->setUltraResolution(value("ultraResolution").toBool());
    if (value("enhancedRes").isValid())
        session_->setUpscale(value("enhancedRes").toBool() ? session_->smoothUpscale() : render::Upscale::Nearest);
    if (value("adaptFullPaletteRange").isValid()) session_->settings().adaptFullPaletteRange = value("adaptFullPaletteRange").toBool();
    if (measurements_)
        for (const char* name : kMeasurementProperties) {
            const QVariant v = value(name);
            if (!v.isValid()) continue;
            if (QLatin1String(name) == QLatin1String("labelBackground")) measurements_->setLabelBackground(v.toBool());
            else measurements_->setProperty(name, v);
        }
}

void SessionStore::nameApplication() {
    QCoreApplication::setApplicationName(QStringLiteral("OpenRMH-IRCAM"));
#ifdef _WIN32
    QCoreApplication::setOrganizationName(QStringLiteral("OpenRMH-IRCAM"));
#endif
}

void SessionStore::load() {
    QSettings s;
    session_->setRadiometricModel(true);  // the viewfinder's default (ADR-045); a saved choice below overrides it
    const bool saved = s.value(QStringLiteral("session/saved"), false).toBool();
    auto& legacy = legacyLines();
    if (!legacy.isEmpty()) {  // the Windows original's file, imported at start-up: its messages
        if (saved) apply(s);
        for (const auto& l : legacy)
            if (log_) log_->writeLine(l.text.toStdString(), l.type);
        legacy.clear();
    } else if (!saved) {
        if (log_) log_->writeLine("No Session Configuration File Found!", StatusType::Normal);
    } else {
        if (log_) {
            log_->writeLine("Session Configuration File Found.", StatusType::Normal);
            log_->writeLine("Loading Last Session Configuration...", StatusType::Normal);
        }
        apply(s);
        if (log_) log_->writeLine("Session Configuration Set.", StatusType::Normal);
    }
    loaded_ = true;
    saved_ = current();
}

}  // namespace ircam::app
