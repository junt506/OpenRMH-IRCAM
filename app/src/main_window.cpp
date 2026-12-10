// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "main_window.h"

#include <functional>

#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextEdit>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>

#include "ircam/camera/replay_backend.h"
#include "ircam/camera/synthetic_backend.h"
#include "ircam/palettes.h"
#include "colorbar_widget.h"
#include "live_view.h"
#include "live_view_tools.h"
#include "status_panel.h"

#ifdef __linux__
#include "ircam/camera/v4l2_backend.h"
#endif
#ifdef _WIN32
#include "ircam/camera/directshow_backend.h"
#endif

// The icons are compiled into the static ircam_app library; a static library's resources are only registered when
// something references them.
static void initAppResources() { Q_INIT_RESOURCE(app); }

namespace ircam::app {
namespace {

const char* const kPageTitles[MainWindow::PageCount] = {"Settings", "Stream", "3D Surface", "Plots", "Emissivity"};
const char* const kMenuIcons[MainWindow::PageCount] = {"ThermalCAMMenuButton", "LiveViewMenuButton", "SurfacePlotMenuButton",
                                                       "TempMeasMenuButton", "EmissivityMenuButton"};
const char* const kUndockIcons[MainWindow::PageCount] = {"ThermalCAMUndockButton", "LiveViewUndockButton", "SurfacePlotUndockButton",
                                                         "TempMeasUndockButton", "EmissivityUndockButton"};

// The menu buttons' look (MainGUI.h: flat, transparent, white bold Arial, icon above the text).
QToolButton* menuButton(QWidget* parent, const QString& text, const QString& icon, int iconSize, int w, int h, double pointSize) {
    auto* b = new QToolButton(parent);
    b->setText(text);
    b->setIcon(QIcon(QStringLiteral(":/maingui/%1.Image.png").arg(icon)));
    b->setIconSize(QSize(iconSize, iconSize));
    b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextUnderIcon);
    b->setFixedSize(w, h);
    b->setAutoRaise(true);
    QFont f(QStringLiteral("Arial"));
    f.setPointSizeF(pointSize);
    f.setBold(true);
    b->setFont(f);
    b->setStyleSheet(QStringLiteral("QToolButton { color: white; border: none; background: transparent; }"
                                    "QToolButton:hover { background-color: rgb(50, 50, 50); }"
                                    "QToolButton:pressed { background-color: rgb(70, 70, 70); }"));
    return b;
}

// A page's window while undocked; closing it hands the page back.
class UndockWindow : public QWidget {
public:
    std::function<void()> onClose;
protected:
    void closeEvent(QCloseEvent* e) override {
        if (onClose) onClose();
        e->accept();
    }
};

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    initAppResources();
    qApp->installEventFilter(this);
    setWindowTitle(QStringLiteral("IRCAM Thermal Viewer"));
    setStyleSheet(QStringLiteral("QMainWindow { background-color: black; }"));

    auto* central = new QWidget(this);
    auto* row = new QHBoxLayout(central);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    row->addWidget(makeLeftPanel());

    auto* split = new QSplitter(Qt::Vertical, central);
    split->setObjectName(QStringLiteral("splitContainer1"));
    pages_ = new QStackedWidget(split);
    pages_->setObjectName(QStringLiteral("MainViewTopPanel"));
    pages_->setStyleSheet(QStringLiteral("QStackedWidget#MainViewTopPanel { background-color: rgb(35, 35, 35); }"));
    status_ = new StatusPanel(split);
    status_->setMinimumHeight(60);
    split->addWidget(pages_);
    split->addWidget(status_);
    split->setStretchFactor(0, 1);
    split->setSizes({1310, 107});  // MainViewTopPanel 1310 of 1417 (MainGUI.resx)
    row->addWidget(split, 1);
    setCentralWidget(central);

    view_ = new LiveView();
    pageWidgets_[SettingsPage] = makeSettingsPage();
    pageWidgets_[StreamPage] = makeStreamPage();
    pageWidgets_[SurfacePage] = makePlaceholderPage(QStringLiteral("3D Surface"));
    pageWidgets_[PlotsPage] = makePlaceholderPage(QStringLiteral("Plots (measurements, histogram, 2D plot)"));
    pageWidgets_[EmissivityPage] = makePlaceholderPage(QStringLiteral("Emissivity table"));
    for (QWidget* page : pageWidgets_) pages_->addWidget(page);
    showPage(SettingsPage);

    connect(view_, &LiveView::cameraError, this, [this](const QString& m) { status_->writeLine(m.toStdString(), StatusType::Error); });
    refreshSources();
}

QWidget* MainWindow::makeLeftPanel() {
    auto* left = new QWidget(this);
    left->setObjectName(QStringLiteral("LeftGUIPanel"));
    left->setFixedWidth(184);
    left->setAttribute(Qt::WA_StyledBackground, true);
    left->setStyleSheet(QStringLiteral("QWidget#LeftGUIPanel { background-color: rgb(32, 32, 32); }"));
    auto* col = new QVBoxLayout(left);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(0);

    auto* logo = new QLabel(left);
    logo->setObjectName(QStringLiteral("TopLeftGUIPanel"));
    logo->setPixmap(QPixmap(QStringLiteral(":/maingui/TopLeftGUIPanel.BackgroundImage.png")).scaled(148, 60, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedHeight(96);  // the logo panel sits in the first 96-pixel row (at 18, 18)
    col->addWidget(logo);

    for (int p = 0; p < PageCount; p++) {
        auto* pair = new QWidget(left);
        auto* h = new QHBoxLayout(pair);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(0);
        const int height = p == EmissivityPage ? 98 : 96;
        auto* main = menuButton(pair, QString::fromLatin1(kPageTitles[p]), QString::fromLatin1(kMenuIcons[p]), 32, 124, height, 8.0);
        main->setObjectName(QString::fromLatin1(kMenuIcons[p]));
        auto* undock = menuButton(pair, QString(), QString::fromLatin1(kUndockIcons[p]), 20, 60, height, 5.0);
        undock->setObjectName(QString::fromLatin1(kUndockIcons[p]));
        undock->setToolTip(QStringLiteral("Undock %1").arg(QString::fromLatin1(kPageTitles[p])));
        connect(main, &QToolButton::clicked, this, [this, p] { showPage(Page(p)); });
        connect(undock, &QToolButton::clicked, this, [this, p] { undockPage(Page(p)); });
        h->addWidget(main);
        h->addWidget(undock);
        col->addWidget(pair);
    }
    col->addStretch(1);
    auto* guide = menuButton(left, QStringLiteral("User Guide"), QStringLiteral("UserGuideButton"), 32, 184, 100, 8.5);
    guide->setObjectName(QStringLiteral("UserGuideButton"));
    connect(guide, &QToolButton::clicked, this, [this] {
        status_->writeLine("The user guide opens in the system PDF viewer once the manual is packaged (Phase 8).", StatusType::Warning);
    });
    auto* about = menuButton(left, QStringLiteral("About?"), QStringLiteral("AboutMenuButton"), 32, 184, 92, 8.5);
    about->setObjectName(QStringLiteral("AboutMenuButton"));
    connect(about, &QToolButton::clicked, this, [this] {
        status_->writeLine("IRCAM Thermal Viewer by Rune Mark Hansen; OpenRMH-IRCAM cross-platform port (MIT).", StatusType::Normal);
    });
    col->addWidget(guide);
    col->addWidget(about);
    return left;
}

QWidget* MainWindow::makeSettingsPage() {
    auto* page = new QWidget();
    page->setStyleSheet(QStringLiteral("QLabel { color: white; } QComboBox, QPushButton { min-height: 26px; }"));
    auto* col = new QVBoxLayout(page);
    auto* title = new QLabel(QStringLiteral("Thermal camera"), page);
    QFont f = title->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.3);
    title->setFont(f);
    col->addWidget(title);
    auto* line = new QHBoxLayout();
    sources_ = new QComboBox(page);
    sources_->setObjectName(QStringLiteral("sources"));
    sources_->setMinimumContentsLength(36);
    line->addWidget(sources_, 1);
    auto* connectButton = new QPushButton(QStringLiteral("Connect"), page);
    connectButton->setObjectName(QStringLiteral("connectButton"));
    connect(connectButton, &QPushButton::clicked, this, [this] {
        QString error;
        if (!connectSource(sources_->currentIndex(), &error)) status_->writeLine(error.toStdString(), StatusType::Error);
    });
    line->addWidget(connectButton);
    auto* refresh = new QPushButton(QStringLiteral("Refresh"), page);
    connect(refresh, &QPushButton::clicked, this, &MainWindow::refreshSources);
    line->addWidget(refresh);
    auto* open = new QPushButton(QStringLiteral("Open RAW file…"), page);
    connect(open, &QPushButton::clicked, this, &MainWindow::openFile);
    line->addWidget(open);
    col->addLayout(line);
    auto* note = new QLabel(QStringLiteral("Camera configuration (correction, ambient, reflected, humidity, emissivity, distance), calibration, "
                                           "range and the camera list as in ThermalCameraGUI follow in Phase 4."),
                            page);
    note->setWordWrap(true);
    col->addWidget(note);
    col->addStretch(1);
    return page;
}

QWidget* MainWindow::makeStreamPage() {
    // LiveViewStream: the tools panel on the left (LiveViewToolsPanel, 172 px), the live view inset in its panel
    // (LiveViewStreamMainPanel at 3, 20), and the colour bar on the right.
    auto* page = new QWidget();
    page->setAutoFillBackground(true);
    QPalette pal = page->palette();
    pal.setColor(QPalette::Window, QColor(35, 35, 35));
    page->setPalette(pal);
    auto* outer = new QHBoxLayout(page);
    outer->setContentsMargins(5, 5, 5, 5);  // panel2 sits at 5, 5 in the form
    outer->setSpacing(0);
    tools_ = new LiveViewTools(view_, status_, page);
    tools_->setFixedWidth(172);
    outer->addWidget(tools_);
    auto* col = new QVBoxLayout();
    col->setContentsMargins(3, 20, 20, 20);
    outer->addLayout(col, 1);

    // "Invert Color Palette" from the live view's context menu (the rest of that menu comes with its elements).
    view_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(view_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu(view_);
        QMenu* invert = menu.addMenu(QStringLiteral("Invert Color Palette"));
        LiveViewSettings& s = view_->settings();
        invert->addAction(QStringLiteral("Invert Live View Palette"), this, [&s] { s.invertLive = !s.invertLive; });
        invert->addAction(QStringLiteral("Invert Live View Dual Palette"), this, [&s] { s.invertDual = !s.invertDual; });
        invert->addAction(QStringLiteral("Invert ColorBar Background Palette"), this, [&s] { s.invertBackground = !s.invertBackground; });
        menu.exec(view_->mapToGlobal(pos));
    });

    // The live view with the colour bar docked on its right (ColorBarMainPanel, 171 px wide).
    auto* row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);
    view_->setParent(page);
    view_->setMinimumSize(256, 192);
    row->addWidget(view_, 1);
    colorBar_ = new ColorBarWidget(page);
    colorBar_->setObjectName(QStringLiteral("colorBar"));
    colorBar_->setFixedWidth(171);
    col->addLayout(row, 1);
    outer->addWidget(colorBar_);
    connect(view_, &LiveView::pipelineChanged, colorBar_, [this](LivePipeline* p) { colorBar_->setModel(p ? &p->colorBar() : nullptr); });
    connect(view_, &LiveView::frameProcessed, colorBar_, [this] {
        const LiveFrame* f = view_->lastFrame();
        if (!f) return;
        const LiveViewSettings& s = view_->settings();
        ColorBarWidget::State st;
        st.livePalette = f->livePalette;
        st.dualPalette = f->dualPalette;
        st.invertLive = s.invertLive;
        st.invertDual = s.invertDual;
        st.dualEnabled = s.dualPaletteEnabled;
        st.maximum = float(f->maximum);
        st.minimum = float(f->minimum);
        st.centre = float(f->centre);
        st.unit = view_->unit();
        colorBar_->setState(st);
    });
    return page;
}

QWidget* MainWindow::makePlaceholderPage(const QString& what) {
    auto* page = new QWidget();
    auto* col = new QVBoxLayout(page);
    auto* label = new QLabel(what + QStringLiteral(": not ported yet (Phase 4, docs/PARITY.md)."), page);
    label->setStyleSheet(QStringLiteral("color: rgb(180, 180, 180);"));
    label->setAlignment(Qt::AlignCenter);
    col->addWidget(label);
    return page;
}

void MainWindow::showPage(Page page) {
    if (undocked_[page]) {
        undocked_[page]->raise();
        undocked_[page]->activateWindow();
        return;
    }
    pages_->setCurrentWidget(pageWidgets_[page]);
}

MainWindow::Page MainWindow::currentPage() const {
    for (int p = 0; p < PageCount; p++)
        if (pages_->currentWidget() == pageWidgets_[p]) return Page(p);
    return SettingsPage;
}

bool MainWindow::isUndocked(Page page) const { return undocked_[page] != nullptr; }

void MainWindow::undockPage(Page page) {
    if (undocked_[page]) return;
    QWidget* content = pageWidgets_[page];
    auto* window = new UndockWindow();
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle(QStringLiteral("IRCAM Thermal Viewer - %1").arg(QString::fromLatin1(kPageTitles[page])));
    window->setStyleSheet(QStringLiteral("background-color: rgb(35, 35, 35);"));
    auto* lay = new QVBoxLayout(window);
    lay->setContentsMargins(0, 0, 0, 0);
    pages_->removeWidget(content);
    content->setParent(window);
    lay->addWidget(content);
    content->show();
    window->onClose = [this, page, content] {
        content->setParent(nullptr);
        pages_->insertWidget(int(page) <= pages_->count() ? int(page) : pages_->count(), content);
        undocked_[page] = nullptr;
        pages_->setCurrentWidget(content);
    };
    undocked_[page] = window;
    window->resize(content->size().expandedTo(QSize(640, 480)));
    window->show();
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
        if (key == QStringLiteral("synthetic") || key.startsWith(QStringLiteral("file:")) || QString::fromStdString(d.id) == id) {
            chosen = &d;
            break;
        }
    if (!chosen) {
        if (error) *error = QStringLiteral("Error: Could Not Connect To The Selected Thermal Camera!");
        return false;
    }
    if (!view_->openCamera(std::move(backend), *chosen, error)) return false;
    tools_->syncFromView();
    status_->writeLine("Thermal Camera Is Connected And Ready.", StatusType::Success);  // the legacy connect message
    showPage(StreamPage);
    return true;
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() != QEvent::KeyPress || !tools_) return QMainWindow::eventFilter(watched, event);
    auto* widget = qobject_cast<QWidget*>(watched);
    if (!widget) return false;
    QWidget* window = widget->window();
    bool ours = window == this;
    for (QWidget* w : undocked_) ours = ours || (w && window == w);
    if (!ours) return false;
    // isLiveViewStreamFormOpen || isTempMeasurementsFormOpen || isSurfacePlotFormOpen.
    const Page page = currentPage();
    const bool open = page == StreamPage || page == SurfacePage || page == PlotsPage || isUndocked(StreamPage) ||
                      isUndocked(SurfacePage) || isUndocked(PlotsPage);
    if (!open) return false;
    // Unlike the legacy form, typing into a text field is left alone.
    QWidget* focus = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(focus) || qobject_cast<QAbstractSpinBox*>(focus)) return false;
    if (auto* te = qobject_cast<QTextEdit*>(focus); te && !te->isReadOnly()) return false;
    const QString text = static_cast<QKeyEvent*>(event)->text();
    if (text.size() != 1) return false;
    return tools_->handleHotKey(text.front());
}

void MainWindow::openFile() {
    const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("Open a RAW snapshot or recording"), QString(),
                                                      QStringLiteral("RAW files (SnapShotRAW_*.png RAWRecording_*.avi);;All files (*)"));
    if (file.isEmpty()) return;
    openedFile_ = file;
    refreshSources();
    QString error;
    if (!connectSource(sources_->count() - 1, &error)) status_->writeLine(error.toStdString(), StatusType::Error);
}

}  // namespace ircam::app
