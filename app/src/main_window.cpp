// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "main_window.h"

#include <QAction>
#include <QComboBox>
#include <QFileDialog>
#include <QLabel>
#include <QStatusBar>
#include <QToolBar>

#include "ircam/camera/replay_backend.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/palettes.h"
#include "live_view.h"

#ifdef __linux__
#include "ircam/camera/v4l2_backend.h"
#endif
#ifdef _WIN32
#include "ircam/camera/directshow_backend.h"
#endif

namespace ircam::app {

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("IRCAM Thermal Viewer"));
    view_ = new LiveView(this);
    view_->setMinimumSize(512, 384);
    setCentralWidget(view_);

    auto* bar = addToolBar(QStringLiteral("Live view"));
    bar->setObjectName(QStringLiteral("liveToolBar"));
    sources_ = new QComboBox(bar);
    sources_->setObjectName(QStringLiteral("sources"));
    sources_->setMinimumContentsLength(28);
    bar->addWidget(sources_);
    auto* connectAction = bar->addAction(QStringLiteral("Connect"));
    connect(connectAction, &QAction::triggered, this, [this] {
        QString error;
        if (!connectSource(sources_->currentIndex(), &error)) status_->setText(error);
    });
    bar->addAction(QStringLiteral("Open RAW file…"), this, &MainWindow::openFile);
    bar->addSeparator();
    run_ = bar->addAction(QStringLiteral("Run"));
    run_->setCheckable(true);
    run_->setShortcut(QKeySequence(Qt::Key_R));
    connect(run_, &QAction::toggled, this, [this](bool on) { view_->setRunning(on); });
    palettes_ = new QComboBox(bar);
    palettes_->setObjectName(QStringLiteral("palettes"));
    for (int i = 0; i < kPaletteCount; i++) palettes_->addItem(QString::fromLatin1(ircam::palette(i).name.data(), int(ircam::palette(i).name.size())));
    palettes_->setCurrentIndex(kDefaultLivePalette);
    connect(palettes_, &QComboBox::currentIndexChanged, this, [this](int i) { view_->settings().livePalette = i; });
    bar->addWidget(palettes_);
    invert_ = bar->addAction(QStringLiteral("Invert"));
    invert_->setCheckable(true);
    connect(invert_, &QAction::toggled, this, [this](bool on) { view_->settings().invertLive = on; });

    status_ = new QLabel(this);
    statusBar()->addWidget(status_, 1);
    connect(view_, &LiveView::frameProcessed, this, [this](double maximum, double minimum, double centre) {
        const QString unit = QStringLiteral("°C");
        status_->setText(LiveView::temperatureLabel("Max", maximum, unit) + QStringLiteral("   ") +
                         LiveView::temperatureLabel("Min", minimum, unit) + QStringLiteral("   ") +
                         LiveView::temperatureLabel("Center", centre, unit) +
                         QStringLiteral("   frames: %1").arg(view_->framesProcessed()));
    });
    connect(view_, &LiveView::cameraError, status_, &QLabel::setText);
    refreshSources();
}

void MainWindow::refreshSources() {
    sources_->clear();
    sources_->addItem(QStringLiteral("Synthetic P2 (made-up scene)"), QStringLiteral("synthetic"));
#ifdef __linux__
    for (const auto& d : cam::V4l2Backend().enumerate())
        sources_->addItem(QString::fromStdString(d.name + "  " + d.node), QStringLiteral("v4l2:") + QString::fromStdString(d.id));
#endif
#ifdef _WIN32
    for (const auto& d : cam::DirectShowBackend().enumerate())
        sources_->addItem(QString::fromStdString(d.name), QStringLiteral("directshow:") + QString::fromStdString(d.id));
#endif
    if (!openedFile_.isEmpty()) sources_->addItem(openedFile_, QStringLiteral("file:") + openedFile_);
}

bool MainWindow::connectSource(int comboIndex, QString* error) {
    const QString key = sources_->itemData(comboIndex).toString();
    std::unique_ptr<cam::ICameraBackend> backend;
    if (key == QStringLiteral("synthetic")) {
        backend = std::make_unique<cam::SyntheticP2Backend>();
    } else if (key.startsWith(QStringLiteral("file:"))) {
        backend = std::make_unique<cam::ReplayBackend>(std::vector<std::string>{key.mid(5).toStdString()});
#ifdef __linux__
    } else if (key.startsWith(QStringLiteral("v4l2:"))) {
        backend = std::make_unique<cam::V4l2Backend>();
#endif
#ifdef _WIN32
    } else if (key.startsWith(QStringLiteral("directshow:"))) {
        backend = std::make_unique<cam::DirectShowBackend>();
#endif
    }
    if (!backend) {
        if (error) *error = QStringLiteral("unknown source");
        return false;
    }
    const auto devices = backend->enumerate();
    const QString id = key.section(QLatin1Char(':'), 1);
    const cam::DeviceInfo* chosen = nullptr;
    for (const auto& d : devices)
        if (id.isEmpty() || key == QStringLiteral("synthetic") || key.startsWith(QStringLiteral("file:")) || QString::fromStdString(d.id) == id) {
            chosen = &d;
            break;
        }
    if (!chosen) {
        if (error) *error = QStringLiteral("the camera is no longer there");
        return false;
    }
    if (!view_->openCamera(std::move(backend), *chosen, error)) return false;
    run_->setChecked(true);
    status_->setText(QStringLiteral("Connected: ") + QString::fromStdString(chosen->name));
    return true;
}

void MainWindow::openFile() {
    const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("Open a RAW snapshot or recording"), QString(),
                                                      QStringLiteral("RAW files (SnapShotRAW_*.png RAWRecording_*.avi);;All files (*)"));
    if (file.isEmpty()) return;
    openedFile_ = file;
    refreshSources();
    QString error;
    if (!connectSource(sources_->count() - 1, &error)) status_->setText(error);
}

}  // namespace ircam::app
