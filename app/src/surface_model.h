// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The 3D surface screen's model (surface design 2026-12-14): the original's view state and mouse handling
// (RMH_OpenGL_SurfacePlot.h TexturePanel_Mouse*), the menu's options (polygon mode, point / line size, Z height scale,
// reset) and, while the screen is shown, each processed frame's colours (ProcessedThermalImage, RGB16) and raw values
// (FrameThermalDataRaw) for the view to mesh. UI-neutral.
#pragma once

#include <cstdint>
#include <vector>

#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QStringList>

#include "ircam/surface_plot.h"

namespace ircam::app {

class LiveSession;

class SurfaceModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY changed)
    Q_PROPERTY(int polygonMode READ polygonMode WRITE setPolygonMode NOTIFY changed)  // 0 Point, 1 Line, 2 Fill
    Q_PROPERTY(int pointSize READ pointSize WRITE setPointSize NOTIFY changed)        // PointPolygonModePointSize 1-5
    Q_PROPERTY(int lineSize READ lineSize WRITE setLineSize NOTIFY changed)           // LinePolygonModeLineSize 1-5
    Q_PROPERTY(int zScaleIndex READ zScaleIndex WRITE setZScaleIndex NOTIFY changed)  // the "Surface Z Height Scale" item
    Q_PROPERTY(QStringList zScaleLabels READ zScaleLabels CONSTANT)
    // Smooth Surface (an addition, owner 2026-12-15): blended colours, lightly smoothed heights and lighting; off, the
    // original's flat-coloured quads.
    Q_PROPERTY(bool smooth READ smooth WRITE setSmooth NOTIFY changed)
    // Hold Height Range (an addition, 2026-12-15): the heights keep a range (the frame's when held, or one set) instead
    // of the frame's own min..max each frame; held, they follow the temperature between low and high, clamped.
    Q_PROPERTY(bool holdRange READ holdRange WRITE setHoldRange NOTIFY changed)
    Q_PROPERTY(double heightLow READ heightLow NOTIFY heldRangeChanged)
    Q_PROPERTY(double heightHigh READ heightHigh NOTIFY heldRangeChanged)
    // The temperatures at the bottom and top of the heights now (held or the frame's), in the display unit.
    Q_PROPERTY(double shownLow READ shownLow NOTIFY rangeChanged)
    Q_PROPERTY(double shownHigh READ shownHigh NOTIFY rangeChanged)
    Q_PROPERTY(QString unit READ unit NOTIFY rangeChanged)
    // Steady Surface (an addition, 2026-12-15): heights averaged over recent frames (sensor noise stops shimmering;
    // moving things lag a little). Off by default, not saved.
    Q_PROPERTY(bool steady READ steady WRITE setSteady NOTIFY changed)
    // Max / min markers (an addition, 2026-12-15): the shown frame's hottest and coldest pixels and temperatures.
    Q_PROPERTY(bool showMarkers READ showMarkers WRITE setShowMarkers NOTIFY changed)
    Q_PROPERTY(QPoint maxPixel READ maxPixel NOTIFY rangeChanged)
    Q_PROPERTY(QPoint minPixel READ minPixel NOTIFY rangeChanged)
    Q_PROPERTY(double frameMax READ frameMax NOTIFY rangeChanged)
    Q_PROPERTY(double frameMin READ frameMin NOTIFY rangeChanged)
public:
    struct Data {
        std::vector<std::uint16_t> rgb, raw;
        std::vector<float> temps;  // the display unit, width x height (the read-out)
        int maxX = -1, maxY = -1, minX = -1, minY = -1;  // the frame's hottest / coldest pixels
        std::uint32_t width = 0, height = 0;
        float rawMax = 0, rawMin = 0;
        std::uint64_t serial = 0;
    };

    explicit SurfaceModel(LiveSession* session, QObject* parent = nullptr);

    bool active() const { return active_; }
    void setActive(bool on);
    int polygonMode() const { return mode_; }
    void setPolygonMode(int mode);  // RMH_OpenGL_SetSurfacePlotPolygonMode
    int pointSize() const { return pointSize_; }
    void setPointSize(int size);  // RMH_OpenGL_SetSurfacePlotPolygonModePointSize
    int lineSize() const { return lineSize_; }
    void setLineSize(int size);  // RMH_OpenGL_SetSurfacePlotPolygonModeLineSize
    int zScaleIndex() const { return zIndex_; }
    void setZScaleIndex(int index);  // RMH_OpenGL_UpdateSurfacePlotMaxZHeight
    float maxZHeight() const { return surfaceZScale(zIndex_); }
    QStringList zScaleLabels() const;
    bool smooth() const { return smooth_; }
    void setSmooth(bool on);
    bool holdRange() const { return hold_; }
    void setHoldRange(bool on);  // on: the shown frame's min..max
    double heightLow() const { return low_; }
    double heightHigh() const { return high_; }
    Q_INVOKABLE void setHeightRange(double low, double high);  // holds; high at least 0.1 above low
    double shownLow() const { return hold_ ? low_ : steady_ ? steadyLow_ : frameLow_; }
    double shownHigh() const { return hold_ ? high_ : steady_ ? steadyHigh_ : frameHigh_; }
    QString unit() const;
    bool steady() const { return steady_; }
    void setSteady(bool on);
    bool showMarkers() const { return markers_; }
    void setShowMarkers(bool on);
    QPoint maxPixel() const { return QPoint(data_.maxX, data_.maxY); }
    QPoint minPixel() const { return QPoint(data_.minX, data_.minY); }
    double frameMax() const { return frameHigh_; }
    double frameMin() const { return frameLow_; }
    // Where an image pixel at its drawn height shows in a view itemWidth x itemHeight (item pixels); NaN if nowhere.
    Q_INVOKABLE QPointF screenPoint(int x, int y, double itemWidth, double itemHeight) const;
    // The shown frame's temperature at an image pixel (NaN off the image or before a frame), and as a line of text
    // ("" off the image).
    Q_INVOKABLE double temperatureAt(int x, int y) const;
    Q_INVOKABLE QString readout(int x, int y) const;
    // Save Surface As STL (an addition): the surface as shown (smooth or not, held or steady), a binary STL solid,
    // 0.5 mm a pixel on a 2 mm base, the heights the Z scale of the image's height. Empty before a frame.
    Q_INVOKABLE QByteArray stl() const;
    const SurfaceViewState& view() const { return view_; }
    const Data& data() const { return data_; }

    // The mouse in item coordinates (TexturePanel_MouseDown / MouseUp / MouseMove / MouseWheel).
    Q_INVOKABLE void press(int button, double x, double y);
    Q_INVOKABLE void move(double x, double y);
    Q_INVOKABLE void release();
    Q_INVOKABLE void wheel(int delta);
    Q_INVOKABLE void reset();  // RMH_OpenGL_ResetSurfacePlotView
    // The panel's size in item pixels: the pointer is mapped into image pixels as the original's
    // RMH_OpenGL_TranslateOverlayPanelMouseX/YPosToTextureX/YPos (x * imageWidth / panelWidth, clamped, rounded).
    Q_INVOKABLE void setPanelSize(double width, double height);

signals:
    void changed();
    void updated();  // a new frame or a new view: redraw
    void rangeChanged();  // each frame: shownLow / shownHigh / unit
    void heldRangeChanged();  // heightLow / heightHigh changed (not every frame)

private:
    void frame();

    LiveSession* session_;
    bool steady_ = false;
    SurfaceSteadyState steadyState_;  // the averaged heights and their range
    double steadyLow_ = 0, steadyHigh_ = 0;  // the averaged range in temperature (the legend, not held)
    bool active_ = false, smooth_ = true, hold_ = false, markers_ = true;
    double low_ = 0, high_ = 1, frameLow_ = 0, frameHigh_ = 0;
    QString lastUnit_;
    int mode_ = 2, pointSize_ = 1, lineSize_ = 1, zIndex_ = 4;
    SurfaceViewState view_;
    int button_ = 0;  // the button held (0 none)
    float grabX_ = 0, grabY_ = 0;  // the click offsets
    double panelW_ = 256, panelH_ = 192;
    int wheelRest_ = 0;  // parts of a notch (touchpads, high-resolution wheels)
    float mapX(double x) const;
    float mapY(double y) const;
    Data data_;
};

}  // namespace ircam::app
