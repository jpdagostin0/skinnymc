// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QUrl>

#include <functional>
#include <memory>

#include "tui/TerminalImage.h"

/// Pictures for the interface, decoded on a worker thread and kept for the whole run. Downloads are cached in
/// <data>/cache/images.
class ImageCache : public QObject {
    Q_OBJECT
   public:
    static ImageCache* instance();

    /// The picture for \a key, read by \a read (on a worker thread), or nullptr while it loads or if there is none.
    const TerminalImage::Picture* fromFile(const QString& key, std::function<QByteArray()> read, int maxSize);
    /// The picture at \a url, or nullptr while it downloads or if there is none.
    const TerminalImage::Picture* fromUrl(const QUrl& url, int maxSize);
    /// Whether loading \a key (or a URL) finished without a picture.
    bool failed(const QString& key) const { return m_failed.contains(key); }

    /// Downloads \a url to the cache (or takes the cached copy) and hands over the bytes; empty if it failed.
    void download(const QUrl& url, std::function<void(const QByteArray&)> done, qint64 maxAgeSecs = -1);

   signals:
    /// A picture finished loading; widgets showing pictures redraw.
    void loaded();

   private:
    explicit ImageCache(QObject* parent);
    void decode(const QString& key, std::function<QByteArray()> read, int maxSize);

    QString m_cacheDir;
    QHash<QString, std::shared_ptr<TerminalImage::Picture>> m_pictures;
    QSet<QString> m_pending;
    QSet<QString> m_failed;
};
