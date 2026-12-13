// SPDX-License-Identifier: MIT
// Copyright (c) 2026 qewave and contributors
#include "plot_view.h"

#include <QPainter>

namespace ircam::app {

PlotView::PlotView(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setOpaquePainting(true);
    setAntialiasing(true);
}

void PlotView::setModel(PlotModel* model) {
    if (model_ == model) return;
    disconnect(updated_);
    model_ = model;
    if (model_) updated_ = connect(model_, &PlotModel::updated, this, [this] { update(); });
    emit modelChanged();
    update();
}

void PlotView::setPointer(QPointF p) {
    if (p == pointer_) return;
    pointer_ = p;
    emit pointerChanged();
    if (model_ && model_->cursorReadout()) update();
}

void PlotView::setPointerInside(bool inside) {
    if (inside == inside_) return;
    inside_ = inside;
    emit pointerChanged();
    update();
}

void PlotView::paint(QPainter* painter) {
    if (!model_) {
        painter->fillRect(QRectF(0, 0, width(), height()), QColor(35, 35, 35));
        return;
    }
    model_->paint(*painter, size(), inside_ ? std::optional<QPointF>(pointer_) : std::nullopt);
}

}  // namespace ircam::app
