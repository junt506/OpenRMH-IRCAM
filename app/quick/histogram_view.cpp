// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "histogram_view.h"

#include <QPainter>

namespace ircam::app {

HistogramView::HistogramView(QQuickItem* parent) : QQuickPaintedItem(parent) { setOpaquePainting(true); }

void HistogramView::setModel(HistogramModel* model) {
    if (model_ == model) return;
    disconnect(updated_);
    model_ = model;
    if (model_) updated_ = connect(model_, &HistogramModel::updated, this, [this] { update(); });
    emit modelChanged();
    update();
}

void HistogramView::paint(QPainter* painter) {
    if (model_) model_->paint(*painter, size());
    else painter->fillRect(QRectF(0, 0, width(), height()), QColor(35, 35, 35));
}

}  // namespace ircam::app
