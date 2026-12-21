// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>
#include <QObject>
#include <QUrl>

#include "tui/TerminalImage.h"

/// Key art for Minecraft versions, from the launcher's patch notes (versions since 1.13).
class VersionArt : public QObject {
    Q_OBJECT
   public:
    explicit VersionArt(QObject* parent = nullptr);

    /// The picture, or nullptr if it isn't loaded (yet) or there is none. Starts loading it.
    const TerminalImage::Picture* picture(const QString& version, int maxSize = 256);

    /// Whether \a version has no picture at all.
    bool missing(const QString& version) const;

   signals:
    void loaded();

   private:
    bool m_indexRequested = false;
    bool m_indexLoaded = false;
    QHash<QString, QUrl> m_urls;
};
