// SPDX-License-Identifier: GPL-3.0-only
#include "PopupWindow.h"

#include <QRect>
#include <QWidget>

namespace PopupWindow {

void attach(QWidget* window, QWidget* owner)
{
    if (!owner) {
        return;
    }
    window->setParent(owner, window->windowFlags() | Qt::Dialog);
    window->setWindowModality(Qt::WindowModal);

    // a comfortable size that always fits inside the owner
    const QRect area = owner->window()->geometry();
    const QSize size = window->size().expandedTo(QSize(900, 640)).boundedTo(area.size() * 0.85).expandedTo(window->minimumSize());
    window->resize(size);
    QRect frame(QPoint(0, 0), size);
    frame.moveCenter(area.center());
    window->move(frame.topLeft());
}

}  // namespace PopupWindow
