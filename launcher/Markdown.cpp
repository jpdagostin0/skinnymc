// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2023 Joshua Goins <josh@redstrate.com>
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

#include "Markdown.h"

#include <md4c-html.h>

QString markdownToHTML(const QString& markdown)
{
    const QByteArray input = markdown.toUtf8();
    QByteArray html;
    const auto append = [](const MD_CHAR* text, MD_SIZE size, void* userdata) { static_cast<QByteArray*>(userdata)->append(text, size); };
    // GitHub dialect; raw HTML is passed through (mod descriptions rely on it)
    if (md_html(input.constData(), static_cast<MD_SIZE>(input.size()), append, &html, MD_DIALECT_GITHUB, 0) != 0) {
        return markdown.toHtmlEscaped();
    }
    return QString::fromUtf8(html);
}
