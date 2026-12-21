// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QUrl>

#include <memory>

#include "tui/TerminalImage.h"

/// Key art for Minecraft versions, from the launcher's patch notes (versions since 1.13).
/// Downloads are cached in <data>/cache/patchnotes.
class VersionArt : public QObject {
    Q_OBJECT
   public:
    explicit VersionArt(QObject* parent = nullptr);

    /// The decoded picture, or nullptr if it isn't loaded (yet) or there is none. Starts loading it.
    const TerminalImage::Image* image(const QString& version);

    /// Whether \a version has no picture at all.
    bool missing(const QString& version) const;

   signals:
    void loaded(const QString& version);

   private:
    void loadIndex();
    void fetch(const QString& version);
    void store(const QString& version, const QByteArray& data);

    QString m_cacheDir;
    bool m_indexRequested = false;
    bool m_indexLoaded = false;
    QHash<QString, QUrl> m_urls;
    QHash<QString, std::shared_ptr<TerminalImage::Image>> m_images;
    QSet<QString> m_pending;
    QSet<QString> m_failed;
};
