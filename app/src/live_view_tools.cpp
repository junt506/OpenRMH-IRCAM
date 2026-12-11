// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "live_view_tools.h"

#include <QComboBox>
#include <QIcon>
#include <QLabel>
#include <QPushButton>

#include "ircam/palettes.h"
#include "live_view.h"
#include "status_panel.h"

namespace ircam::app {
namespace {

struct Spec {
    const char* name;  // the designer's control name, also its icon (`:/liveviewtools/<name>.Image.png`)
    int x, y, w, h;
    const char* tip;   // LiveViewTooTips text
    bool ported;
};

// LiveViewTools.h InitializeComponent: positions, sizes and tooltips, in Button order.
constexpr Spec kSpecs[LiveViewTools::ButtonCount] = {
    {"LiveViewRunStopButton", 9, 12, 134, 48, "Live Vew Run/Stop\nRun/Stop HotKey: H\nSingle Trigger HotKey: O", true},
    {"CalibrateCameraButton", 9, 195, 64, 48, "Calibrate Camera\nHotKey: Q", false},
    {"TempRangeButton", 78, 195, 65, 48, "Change Temperature Range\nHotKey: T", false},
    {"MaxTempTrackButton", 9, 249, 64, 48, "Track Maximum Temperature\nHotKey: 1", true},
    {"MinTempTrackButton", 79, 249, 64, 48, "Track Minimum Temperature\nHotKey: 2", true},
    {"CenterTempTrackButton", 9, 303, 64, 48, "Track Center Temperature\nHotKey: 3", true},
    {"AddTempMeasButton", 79, 303, 64, 48, "Add Temperature Measurement\nHotKey: 4", false},
    {"AddTempSpecLineButton", 9, 357, 64, 48, "Add Temperature Spectrum Line\nHotKey: 5", false},
    {"ShowLineHistButton", 79, 357, 64, 48, "Show Live View Histogram\nHotKey: 6", false},
    {"AddROIMeasButton", 9, 411, 64, 48, "Add Region Of Interest\nAdjustable Box\nHotKey: 7", false},
    {"CursorTempTrackButton", 79, 411, 64, 48, "Track Mouse Cursor \nTemperature\nHotKey: 8", false},
    {"DualColorPaletteButton", 9, 465, 64, 48, "Toggle Live View\nDual Color Palette Box\nHotKey: 9", false},
    {"UltraResolutionButton", 79, 465, 64, 48, "Toggle Ultra \nResolution Mode\nHotKey: U", false},
    {"ImageSharpButton", 9, 519, 64, 48, "Toggle Live View \nImage Sharpening\nHotKey: Y", true},
    {"EnhancedResButton", 79, 519, 64, 48, "Toggle Enhanced \nResolution Mode\nHotKey: X", true},
    {"FixedAspectRatioButton", 9, 573, 64, 48, "Toggle Live View \nFixed Aspect Ratio\nHotKey: A", true},
    {"SnapshotButton", 79, 573, 64, 48, "Take Live View\nSnapshot\nHotKey: S", false},
    {"RecordButton", 9, 627, 64, 48, "Open Screen Capture Tool\nHotKey: V", false},
    {"RecordingButton", 79, 627, 64, 48, "Record Live View Data\nFor Post-Analysis.\nClick To Toggle Start/Stop", false},
    {"TempUnitCButton", 9, 681, 64, 48, "Change Temperature Unit: Celsius\nHotKey: C", true},
    {"PeriodicTimerTriggerButton", 79, 681, 64, 48, "Start Periodic Trigger Timer\nHotKey: P", false},
    {"TempUnitKButton", 9, 735, 64, 48, "Change Temperature Unit: Kelvin\nHotKey: K", true},
    {"SaveTempFrameDataButton", 79, 735, 64, 48, "Save Full Frame \nTemperature Data\nTo CSV FIle.", false},
    {"TempUnitFButton", 9, 789, 64, 48, "Change Temperature Unit: Fahrenheit\nHotKey: F", true},
    {"ShowLiveViewStatisticsButton", 79, 789, 64, 48, "Show Live View Statistics", false},
};

QString buttonStyle(const QColor& border) {
    return QStringLiteral("QPushButton { background-color: rgb(40, 40, 40); color: white; border: 1px solid %1;"
                          " font: bold 9pt \"Arial\"; text-align: left; padding-left: 4px; }"
                          "QPushButton:disabled { background-color: rgb(40, 40, 40); }")
        .arg(border.name());
}

}  // namespace

LiveViewTools::LiveViewTools(LiveView* view, StatusPanel* status, QWidget* parent)
    : QWidget(parent), view_(view), status_(status) {
    setObjectName(QStringLiteral("liveViewTools"));
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor(35, 35, 35));  // the form's BackColor
    setPalette(pal);
    setMinimumSize(151, 845);

    for (int i = 0; i < ButtonCount; i++) {
        const Spec& s = kSpecs[i];
        auto* b = new QPushButton(this);
        b->setObjectName(QString::fromLatin1(s.name));
        b->setGeometry(s.x, s.y, s.w, s.h);
        b->setIcon(QIcon(QStringLiteral(":/liveviewtools/%1.Image.png").arg(QLatin1String(s.name))));
        b->setIconSize(QSize(32, 32));
        b->setFocusPolicy(Qt::NoFocus);
        QString tip = QString::fromLatin1(s.tip);
        if (!s.ported) tip += QStringLiteral("\n(not ported yet)");
        b->setToolTip(tip);
        b->setEnabled(s.ported);
        buttons_[i] = b;
        borders_[i] = kIdle;
        b->setStyleSheet(buttonStyle(kIdle));
        connect(b, &QPushButton::clicked, this, [this, i] { press(static_cast<Button>(i)); });
    }
    // "  Live View\r\n  Run/Stop", the icon on the right (ImageAlign MiddleRight).
    buttons_[RunStop]->setText(QStringLiteral("  Live View\n  Run/Stop"));
    buttons_[RunStop]->setLayoutDirection(Qt::RightToLeft);

    auto label = [this](const char* text, int y, int w) {
        auto* l = new QLabel(QString::fromLatin1(text), this);
        l->setGeometry(9, y, w, 15);
        l->setAlignment(Qt::AlignCenter);
        l->setStyleSheet(QStringLiteral("color: white; font: bold 8.5pt \"Arial\";"));
    };
    auto combo = [this](const char* name, int y, int index) {
        auto* c = new QComboBox(this);
        c->setObjectName(QString::fromLatin1(name));
        c->setGeometry(9, y, 134, 24);
        c->setStyleSheet(QStringLiteral("QComboBox { background-color: rgb(35, 35, 35); color: white; font: bold 10pt \"Arial\";"
                                        " border: 1px solid rgb(60, 60, 60); }"
                                        "QComboBox QAbstractItemView { background-color: rgb(35, 35, 35); color: white; }"));
        for (int i = 0; i < kPaletteCount; i++)
            c->addItem(QString::fromLatin1(ircam::palette(i).name.data(), int(ircam::palette(i).name.size())));
        c->setCurrentIndex(index);
        c->setFocusPolicy(Qt::ClickFocus);
        return c;
    };
    label("Live Color Palette:", 66, 109);
    live_ = combo("ColorPaletteComboBox", 81, view_->settings().livePalette);
    label("Dual Color Palette:", 105, 111);
    dual_ = combo("DualColorPaletteComboBox", 120, view_->settings().dualPalette);
    label("ColorBar Back Palette:", 144, 135);
    background_ = combo("ColorBarBackPaletteComboBox", 159, view_->settings().backgroundPalette);
    connect(live_, &QComboBox::currentIndexChanged, this, [this](int i) { view_->settings().livePalette = i; });
    connect(dual_, &QComboBox::currentIndexChanged, this, [this](int i) { view_->settings().dualPalette = i; });
    connect(background_, &QComboBox::currentIndexChanged, this, [this](int i) { view_->settings().backgroundPalette = i; });

    syncFromView();
}

void LiveViewTools::setBorder(Button b, const QColor& c) {
    if (borders_[b] == c && !buttons_[b]->styleSheet().isEmpty()) return;
    borders_[b] = c;
    buttons_[b]->setStyleSheet(buttonStyle(c));
}

void LiveViewTools::syncFromView() {
    // Run lime, Stop red; a single trigger turns it yellow until Run/Stop is pressed again (the legacy flag colours).
    if (view_->running()) single_ = false;
    setBorder(RunStop, single_ ? kSingle : view_->running() ? kOn : kStopped);
    setBorder(Sharpen, view_->settings().sharpening ? kOn : kIdle);
    setBorder(EnhancedRes, view_->upscale() != render::Upscale::Nearest ? kOn : kIdle);
    setBorder(FixedAspect, view_->fixedAspect() ? kOn : kIdle);
    setBorder(MaxTrack, view_->tracking().maximum ? kOn : kIdle);
    setBorder(MinTrack, view_->tracking().minimum ? kOn : kIdle);
    setBorder(CentreTrack, view_->tracking().centre ? kOn : kIdle);
    setBorder(UnitC, unit_ == Unit::Celsius ? kOn : kIdle);
    setBorder(UnitF, unit_ == Unit::Fahrenheit ? kOn : kIdle);
    setBorder(UnitK, unit_ == Unit::Kelvin ? kOn : kIdle);
}

void LiveViewTools::press(Button b) {
    if (!kSpecs[b].ported) return;
    switch (b) {
    case RunStop:  // RMH_ThermalViewer_ToggleLiveViewStreamRunStop
        single_ = false;
        view_->setRunning(!view_->running());
        break;
    case MaxTrack: view_->tracking().maximum = !view_->tracking().maximum; break;  // RMH_ThermalViewer_Toggle...Tracking
    case MinTrack: view_->tracking().minimum = !view_->tracking().minimum; break;
    case CentreTrack: view_->tracking().centre = !view_->tracking().centre; break;
    case Sharpen: view_->settings().sharpening = !view_->settings().sharpening; break;
    case EnhancedRes:  // RMH_OpenGL_EnableTextureLinearInterpolation
        view_->setUpscale(view_->upscale() == render::Upscale::Nearest ? render::Upscale::Bilinear : render::Upscale::Nearest);
        break;
    case FixedAspect: view_->setFixedAspect(!view_->fixedAspect()); break;
    case UnitC: changeUnit(Unit::Celsius); break;
    case UnitF: changeUnit(Unit::Fahrenheit); break;
    case UnitK: changeUnit(Unit::Kelvin); break;
    default: break;
    }
    syncFromView();
    view_->update();
}

void LiveViewTools::triggerSingleFrame() {
    view_->triggerSingleFrame();
    single_ = true;
    syncFromView();
}

void LiveViewTools::changeUnit(Unit u) {
    // RMH_ThermalViewer_ChangeTemperatureUnit: nothing happens when the unit is already selected.
    if (u == unit_) return;
    unit_ = u;
    switch (u) {
    case Unit::Celsius:
        view_->setUnit(QStringLiteral("°C"), 1.0f, 0.0f);
        status_->writeLine("Temperature Measurement Unit Changed To: Celsius.", StatusType::Normal);
        break;
    case Unit::Fahrenheit:
        view_->setUnit(QStringLiteral("°F"), 1.8f, 32.0f);
        status_->writeLine("Temperature Measurement Unit Changed To: Fahrenheit.", StatusType::Normal);
        break;
    case Unit::Kelvin:
        view_->setUnit(QStringLiteral("K"), 1.0f, 273.15f);
        status_->writeLine("Temperature Measurement Unit Changed To: Kelvin.", StatusType::Normal);
        break;
    }
    // TempUnitCButton_Click: re-read the frame's temperatures in the new unit and restart the manual colour-bar range
    // from them (ColorBarInitialManualRangeMax/MinTemp).
    if (view_->lastFrame()) {
        LiveViewSettings& s = view_->settings();
        view_->pipeline()->readTemperatures(s.unitScale, s.unitOffset);
        s.manualMax = view_->lastFrame()->maximum;
        s.manualMin = view_->lastFrame()->minimum;
        view_->update();
    }
}

bool LiveViewTools::handleHotKey(QChar key) {
    switch (key.toUpper().unicode()) {
    case '1': press(MaxTrack); return true;
    case '2': press(MinTrack); return true;
    case '3': press(CentreTrack); return true;
    case 'H': press(RunStop); return true;
    case 'O': triggerSingleFrame(); return true;
    case 'Y': press(Sharpen); return true;
    case 'X': press(EnhancedRes); return true;
    case 'A': press(FixedAspect); return true;
    case 'C': press(UnitC); return true;
    case 'F': press(UnitF); return true;
    case 'K': press(UnitK); return true;
    // Hotkeys of features not ported yet: taken, so they do nothing else.
    case '4': case '5': case '6': case '7': case '8': case '9':
    case 'Q': case 'T': case 'U': case 'S': case 'V': case 'M': case 'N': case 'P': case 'R':
        return true;
    default: return false;
    }
}

}  // namespace ircam::app
