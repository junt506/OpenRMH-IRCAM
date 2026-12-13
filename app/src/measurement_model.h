// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live view's measurement elements, without any drawing: spots TM1-TM10, lines 1-5 and regions of interest 1-10
// (src/RMH_Application_ThermalViewer.cpp, src/RMH_OpenGL_Winforms.h), and the mouse-cursor temperature. The original's
// rules: the first free index, the limits and their warnings, start positions and sizes, the minimum ROI size, the
// selected element drawn in the selected colour, the drawing order between kinds, the label texts, and readings from
// the frame's measured data in the selected unit (refreshed on every frame and on a unit change). The port's own
// choices (ADR-017): within a kind the last grabbed is drawn on top, and elements may reach the image's edge pixels.
#pragma once

#include <array>
#include <vector>

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "ircam/line_analysis.h"
#include "ircam/measurements.h"

namespace ircam::app {

class LiveSession;
class StatusLog;
class UndoHistory;

enum class ElementKind { Spot = 0, Line = 1, Roi = 2 };

class MeasurementModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool cursorEnabled READ cursorEnabled WRITE setCursorEnabled NOTIFY changed)
    Q_PROPERTY(QString cursorLabel READ cursorLabel NOTIFY changed)
    Q_PROPERTY(QPointF cursorPos READ cursorPos NOTIFY changed)
    Q_PROPERTY(bool labelBackground READ labelBackground WRITE setLabelBackground NOTIFY changed)
    Q_PROPERTY(QColor spotSelected MEMBER spotSelected_ NOTIFY changed)
    Q_PROPERTY(QColor spotPassive MEMBER spotPassive_ NOTIFY changed)
    Q_PROPERTY(QColor lineSelected MEMBER lineSelected_ NOTIFY changed)
    Q_PROPERTY(QColor linePassive MEMBER linePassive_ NOTIFY changed)
    Q_PROPERTY(QColor roiSelected MEMBER roiSelected_ NOTIFY changed)
    Q_PROPERTY(QColor roiPassive MEMBER roiPassive_ NOTIFY changed)
    Q_PROPERTY(QColor maxColour MEMBER maxColour_ NOTIFY changed)
    Q_PROPERTY(QColor minColour MEMBER minColour_ NOTIFY changed)
    // Each spot in its own colour (distinctColour(index), the owner's request 2026-12-12); classicColours restores the
    // original's selected/passive colours.
    Q_PROPERTY(bool classicColours MEMBER classicColours_ NOTIFY changed)
    Q_PROPERTY(QColor centreColour MEMBER centreColour_ NOTIFY changed)                    // CenterCrosshairColor
    Q_PROPERTY(QColor labelColour MEMBER labelColour_ NOTIFY changed)                      // CommonLabelColor
    Q_PROPERTY(QColor labelBackgroundColour MEMBER labelBackgroundColour_ NOTIFY changed)  // CommonLabelBackgroundColor
    // MovableObjectsRenderZOrder: which kind is drawn (and grabbed) in front, _ZOrden_CrosshairsInFront (0),
    // _ZOrden_RectanglesInFront (1, the default) or _ZOrden_LinesInFront (2).
    Q_PROPERTY(int zOrder MEMBER zOrder_ NOTIFY changed)
    // The zoom window's region (the split view's zoom box) while split view is on: {max, min, maxPos, minPos,
    // maxLabel, minLabel}, empty otherwise. The original computes these (ZoomROI...) but never drew them (ADR-018).
    Q_PROPERTY(QVariantMap zoom READ zoom NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)  // bumps on every change, for QML bindings
public:
    static constexpr int kMaxSpots = 10, kMaxLines = 5, kMaxRois = 10;  // _MaxNumberOfMovable...

    MeasurementModel(LiveSession* session, StatusLog* log, QObject* parent = nullptr);

    // What undo saves and restores: the elements' places and the look. Order and selection come back with it but do
    // not count as a change (a click that only selects is no step).
    struct State {
        std::array<bool, kMaxSpots> spotOn{};
        std::array<QPointF, kMaxSpots> spotPos{};
        std::array<bool, kMaxLines> lineOn{};
        std::array<QPointF, kMaxLines> lineP0{}, lineP1{};
        std::array<bool, kMaxRois> roiOn{};
        std::array<QRectF, kMaxRois> roiRect{};
        std::vector<QColor> colours;
        bool labelBackground = true, classicColours = false;
        int zOrder = 1;
        std::array<std::vector<int>, 3> order;
        std::array<int, 3> selected{};
        bool operator==(const State& o) const {
            return spotOn == o.spotOn && spotPos == o.spotPos && lineOn == o.lineOn && lineP0 == o.lineP0 && lineP1 == o.lineP1 &&
                   roiOn == o.roiOn && roiRect == o.roiRect && colours == o.colours && labelBackground == o.labelBackground &&
                   classicColours == o.classicColours && zOrder == o.zOrder;
        }
    };
    State state() const;
    void restore(const State& s);  // re-clamped to the current frame
    void setUndo(UndoHistory* undo) { undo_ = undo; }
    Q_INVOKABLE void checkpoint(const QString& what);  // before a change from the UI (a drag, a menu colour)

    Q_INVOKABLE int add(int kind);  // the new index, or -1 at the limit (with the legacy warning)
    Q_INVOKABLE void remove(int kind, int index);
    Q_INVOKABLE void removeAll(int kind);
    Q_INVOKABLE void removeAllElements();
    Q_INVOKABLE void bringToFront(int kind, int index);
    Q_INVOKABLE QVariantList order(int kind) const;  // active indices, back to front
    Q_INVOKABLE void moveSpot(int index, QPointF pos);
    Q_INVOKABLE void moveLine(int index, QPointF p0, QPointF p1);
    Q_INVOKABLE void setRoi(int index, QRectF rect);
    // QML read access: spot {active, pos, value, label, colour}; line {active, p0, p1, max, min, average, maxPos,
    // minPos, maxLabel, minLabel, colour}; roi {active, rect, title, max, min, average, maxPos, minPos, maxLabel,
    // minLabel, colour}.
    Q_INVOKABLE QSizeF minimumRoiSize() const;
    // TM1..TM10's colours: lime, magenta, cyan, yellow, orange, white, pink, sky blue, mint, violet (dark-outlined, so
    // each shows on any palette).
    Q_INVOKABLE static QColor distinctColour(int index);  // MinimumRectWidth/Height for the current frame
    Q_INVOKABLE QVariantMap spot(int index) const;
    Q_INVOKABLE QVariantMap line(int index) const;
    Q_INVOKABLE QVariantMap roi(int index) const;

    int count(ElementKind kind) const;
    Q_INVOKABLE int countOf(int kind) const { return count(static_cast<ElementKind>(kind)); }
    bool refused(ElementKind kind) const { return refused_[std::size_t(kind)]; }

    bool cursorEnabled() const { return cursorEnabled_; }
    void setCursorEnabled(bool on);
    Q_INVOKABLE void setCursor(QPointF pos);
    Q_INVOKABLE void clearCursor();
    QString cursorLabel() const { return cursorEnabled_ && cursorValid_ ? cursorLabel_ : QString(); }
    QPointF cursorPos() const { return cursorPos_; }
    double cursorValue() const;  // the cursor's reading in the selected unit; NaN while it shows none

    bool labelBackground() const { return labelBackground_; }
    void setLabelBackground(bool on);

    void clampTo(QSize frame);  // keep every element inside a frame of this size
    int revision() const { return revision_; }
    QVariantMap zoom() const { return zoom_; }

signals:
    void changed();

private:
    struct Spot {
        bool active = false;
        QPointF pos;
        double value = 0.0;
        QString label;
    };
    struct Line {
        bool active = false;
        QPointF p0, p1;
        LineStatistics stats;
        QString maxLabel, minLabel;
    };
    struct Roi {
        bool active = false;
        QRectF rect;
        RoiStatistics stats;
        QString maxLabel, minLabel;
    };

    QSize frameSize() const;
    QPointF clampPoint(QPointF p) const;
    QRectF clampRect(QRectF r) const;
    void refresh();  // readings and labels from the last frame
    void touched();
    std::vector<int>& orderOf(ElementKind kind) { return order_[std::size_t(kind)]; }

    LiveSession* session_;
    StatusLog* log_;
    std::array<Spot, kMaxSpots> spots_{};
    std::array<Line, kMaxLines> lines_{};
    std::array<Roi, kMaxRois> rois_{};
    std::array<std::vector<int>, 3> order_;
    std::array<bool, 3> refused_{};
    std::array<int, 3> selected_{{-1, -1, -1}};
    bool cursorEnabled_ = false, cursorValid_ = false, labelBackground_ = true;
    double cursorValue_ = 0.0;
    QPointF cursorPos_;
    QString cursorLabel_;
    int revision_ = 0;
    QVariantMap zoom_;
    QColor spotSelected_{0, 255, 0}, spotPassive_{255, 255, 255};
    QColor lineSelected_{0, 255, 0}, linePassive_{255, 255, 255};
    QColor roiSelected_{0, 255, 0}, roiPassive_{255, 255, 255};
    QColor maxColour_{255, 0, 0}, minColour_{0, 127, 255}, centreColour_{255, 255, 255};
    QColor labelColour_{255, 255, 255}, labelBackgroundColour_{35, 35, 35};
    int zOrder_ = 1;
    bool classicColours_ = false;
    UndoHistory* undo_ = nullptr;
    int undoDepth_ = 0;  // inside a compound change (remove all): its parts record nothing
};

}  // namespace ircam::app
