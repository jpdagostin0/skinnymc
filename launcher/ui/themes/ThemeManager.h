// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2024 Tayou <git@tayou.org>
 *  Copyright (C) 2024 TheKodeToad <TheKodeToad@proton.me>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <QColor>
#include <QMap>
#include <QWidget>

#include "MessageLevel.h"

struct LogColors {
    QMap<MessageLevel, QColor> background;
    QMap<MessageLevel, QColor> foreground;
};

/// Uses the system widget style and palette.
class ThemeManager {
   public:
    ThemeManager();
    ~ThemeManager();

    void applyCurrentlySelectedTheme(bool initial = false);

    const LogColors& getLogColors() { return m_logColors; }

   private:
    void applyPalette();

    // On non-Mac systems, this is a no-op.
    void setTitlebarColorOnMac(WId windowId, const QColor& color);
    // This also will set the titlebar color of newly opened windows after this method is called.
    // On non-Mac systems, this is a no-op.
    void setTitlebarColorOfAllWindowsOnMac(const QColor& color);
    // On non-Mac systems, this is a no-op.
    void stopSettingNewWindowColorsOnMac();
#ifdef Q_OS_MACOS
    NSObject* m_windowTitlebarObserver = nullptr;
#endif

    QString m_defaultStyle;
    LogColors m_logColors;
};
