// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
//
// The live view histogram's panel surface (histogram design 2026-12-14): HistogramModel::paint at the item's size,
// redrawn on every new histogram.
#pragma once

#include <QPointer>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

#include "histogram_model.h"

namespace ircam::app {

class HistogramView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ircam::app::HistogramModel* model READ model WRITE setModel NOTIFY modelChanged)
public:
    explicit HistogramView(QQuickItem* parent = nullptr);
    HistogramModel* model() const { return model_; }
    void setModel(HistogramModel* model);
    void paint(QPainter* painter) override;

signals:
    void modelChanged();

private:
    QPointer<HistogramModel> model_;
    QMetaObject::Connection updated_;
};

}  // namespace ircam::app
