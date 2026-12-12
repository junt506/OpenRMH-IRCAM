// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The viewfinder's temperature tape: the original colour bar (RMH_OpenGL_ColorBar) redrawn in the A1 style on the
// right edge. All behaviour is ColorBarModel's, in its 24 x 272 unit scene stretched over the item (strip 8..264):
// range modes, wheel offsets, draggable MAX/MIN tags, tick and tag labels, the MAX/MIN/Center arrows and the
// out-of-range indicators. It drives the live pipeline's model, so a dragged tag moves the manual AGC range.
#pragma once

#include <QQuickPaintedItem>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include "ircam/colorbar.h"

namespace ircam::app {

class LiveSession;

class TemperatureTapeItem : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ircam::app::LiveSession* session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(int minorTicks MEMBER minorTicks_ NOTIFY appearanceChanged)    // NmbOfColorBarTempTicks (15)
    Q_PROPERTY(bool centreArrow MEMBER centreArrow_ NOTIFY appearanceChanged)  // ColorBarCenterTrackEnableFlag
public:
    static constexpr double kUnitsWide = 24.0, kUnitsHigh = 272.0;

    explicit TemperatureTapeItem(QQuickItem* parent = nullptr);

    LiveSession* session() const { return session_; }
    void setSession(LiveSession* session);
    ColorBarModel& model();
    const ColorBarModel& model() const;

    Q_INVOKABLE QStringList tickLabels() const;               // the model's tick labels in the session unit
    Q_INVOKABLE QPointF unitsToItem(double ux, double uy) const;
    Q_INVOKABLE QRectF tagRect(int tag) const;
    Q_INVOKABLE QString tagText(int tag) const;
    // False with Balanced contrast: the MAX/MIN tags assume a linear scale, so they are hidden (and not draggable).
    Q_INVOKABLE bool tagsShown() const;  // what the tag shows: "MAX"/"MIN", or a temperature once moved
    static int tagFontPixels() { return 8; }  // room for a moved tag's temperature ("-123.4°F") left of the strip  // the drawn MAX/MIN tag body (without its arrow), item coordinates
    QPointF itemToUnits(QPointF p) const;                    // the legacy mouse translation (clamped, rounded)

    void paint(QPainter* painter) override;

signals:
    void sessionChanged();
    void appearanceChanged();
    void rangeChanged();  // a tag moved or the wheel changed an offset

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    QString unit() const;

    LiveSession* session_ = nullptr;
    ColorBarModel own_;  // an idle bar when no camera is open
    int minorTicks_ = 15;
    bool centreArrow_ = false;
};

}  // namespace ircam::app
