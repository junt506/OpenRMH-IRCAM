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

struct Geometry {
    int x, y, w, h;
};

// LiveViewTools.h InitializeComponent positions and sizes, in ToolController::Tool order.
constexpr Geometry kGeometry[ToolController::ToolCount] = {
    {9, 12, 134, 48},  // LiveViewRunStopButton
    {9, 195, 64, 48},  // CalibrateCameraButton
    {78, 195, 65, 48},  // TempRangeButton
    {9, 249, 64, 48},  // MaxTempTrackButton
    {79, 249, 64, 48},  // MinTempTrackButton
    {9, 303, 64, 48},  // CenterTempTrackButton
    {79, 303, 64, 48},  // AddTempMeasButton
    {9, 357, 64, 48},  // AddTempSpecLineButton
    {79, 357, 64, 48},  // ShowLineHistButton
    {9, 411, 64, 48},  // AddROIMeasButton
    {79, 411, 64, 48},  // CursorTempTrackButton
    {9, 465, 64, 48},  // DualColorPaletteButton
    {79, 465, 64, 48},  // UltraResolutionButton
    {9, 519, 64, 48},  // ImageSharpButton
    {79, 519, 64, 48},  // EnhancedResButton
    {9, 573, 64, 48},  // FixedAspectRatioButton
    {79, 573, 64, 48},  // SnapshotButton
    {9, 627, 64, 48},  // RecordButton
    {79, 627, 64, 48},  // RecordingButton
    {9, 681, 64, 48},  // TempUnitCButton
    {79, 681, 64, 48},  // PeriodicTimerTriggerButton
    {9, 735, 64, 48},  // TempUnitKButton
    {79, 735, 64, 48},  // SaveTempFrameDataButton
    {9, 789, 64, 48},  // TempUnitFButton
    {79, 789, 64, 48},  // ShowLiveViewStatisticsButton
};

QString buttonStyle(const QColor& border) {
    return QStringLiteral("QPushButton { background-color: rgb(40, 40, 40); color: white; border: 1px solid %1;"
                          " font: bold 9pt \"Arial\"; text-align: left; padding-left: 4px; }"
                          "QPushButton:disabled { background-color: rgb(40, 40, 40); }")
        .arg(border.name());
}

}  // namespace

LiveViewTools::LiveViewTools(LiveView* view, StatusPanel* status, QWidget* parent)
    : QWidget(parent), view_(view), controller_(view->session(), status->log()) {
    setObjectName(QStringLiteral("liveViewTools"));
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor(35, 35, 35));  // the form's BackColor
    setPalette(pal);
    setMinimumSize(151, 845);

    for (int i = 0; i < ButtonCount; i++) {
        const Geometry& g = kGeometry[i];
        auto* b = new QPushButton(this);
        const QString name = controller_.controlName(i);
        b->setObjectName(name);
        b->setGeometry(g.x, g.y, g.w, g.h);
        b->setIcon(QIcon(QStringLiteral(":/liveviewtools/%1.Image.png").arg(name)));
        b->setIconSize(QSize(32, 32));
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(controller_.toolTip(i));
        b->setEnabled(controller_.ported(i));
        buttons_[i] = b;
        connect(b, &QPushButton::clicked, this, [this, i] { controller_.press(i); });
    }
    // "  Live View\r\n  Run/Stop", the icon on the right (ImageAlign MiddleRight).
    buttons_[RunStop]->setText(QStringLiteral("  Live View\n  Run/Stop"));
    buttons_[RunStop]->setLayoutDirection(Qt::RightToLeft);
    connect(&controller_, &ToolController::changed, this, &LiveViewTools::syncFromView);
    // The legacy buttons refresh the (possibly frozen) image, e.g. a tracker switched on while stopped.
    connect(&controller_, &ToolController::changed, view_, qOverload<>(&QWidget::update));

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

void LiveViewTools::syncFromView() {
    for (int i = 0; i < ButtonCount; i++) {
        const QColor c = controller_.border(i);
        if (shown_[i] == c && !buttons_[i]->styleSheet().isEmpty()) continue;
        shown_[i] = c;
        buttons_[i]->setStyleSheet(buttonStyle(c));
    }
}

}  // namespace ircam::app
