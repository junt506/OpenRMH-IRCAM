// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The Plots screen's drawing surface (plots design 2026-12-13): PlotModel::paint at the item's size, redrawn on every
// new sample, setting change or pointer move. The pointer (hover position) feeds the cursor readout.
#pragma once

#include <QPointer>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

#include "plot_model.h"

namespace ircam::app {

class PlotView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ircam::app::PlotModel* model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QPointF pointer READ pointer WRITE setPointer NOTIFY pointerChanged)
    Q_PROPERTY(bool pointerInside READ pointerInside WRITE setPointerInside NOTIFY pointerChanged)
public:
    explicit PlotView(QQuickItem* parent = nullptr);

    PlotModel* model() const { return model_; }
    void setModel(PlotModel* model);
    QPointF pointer() const { return pointer_; }
    void setPointer(QPointF p);
    bool pointerInside() const { return inside_; }
    void setPointerInside(bool inside);

    void paint(QPainter* painter) override;

signals:
    void modelChanged();
    void pointerChanged();

private:
    QPointer<PlotModel> model_;
    QMetaObject::Connection updated_;
    QPointF pointer_;
    bool inside_ = false;
};

}  // namespace ircam::app
