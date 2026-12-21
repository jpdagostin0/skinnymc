// SPDX-License-Identifier: GPL-3.0-only
#pragma once

class QWidget;

namespace PopupWindow {
/// Turns a top-level window into a sub-window of \a owner, the way the New Instance dialog opens:
/// transient and window-modal, sized to fit inside the owner and centred on it.
void attach(QWidget* window, QWidget* owner);
}  // namespace PopupWindow
