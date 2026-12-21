// SPDX-License-Identifier: GPL-3.0-only
#include "tui/ImageCache.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QtConcurrentRun>

#include "Application.h"
#include "FileSystem.h"

using TerminalImage::Picture;

ImageCache* ImageCache::instance()
{
    static ImageCache* s_instance = new ImageCache(APPLICATION);
    return s_instance;
}

ImageCache::ImageCache(QObject* parent) : QObject(parent), m_cacheDir(FS::PathCombine(APPLICATION->dataRoot(), "cache", "images")) {}

const Picture* ImageCache::fromFile(const QString& key, std::function<QByteArray()> read, int maxSize)
{
    if (const auto it = m_pictures.constFind(key); it != m_pictures.cend()) {
        return it->get();
    }
    if (!m_pending.contains(key) && !m_failed.contains(key)) {
        decode(key, std::move(read), maxSize);
    }
    return nullptr;
}

const Picture* ImageCache::fromUrl(const QUrl& url, int maxSize)
{
    const QString key = url.toString();
    if (const auto it = m_pictures.constFind(key); it != m_pictures.cend()) {
        return it->get();
    }
    if (url.isEmpty() || m_pending.contains(key) || m_failed.contains(key)) {
        return nullptr;
    }
    m_pending.insert(key);
    download(url, [this, key, maxSize](const QByteArray& data) { decode(key, [data] { return data; }, maxSize); });
    return nullptr;
}

void ImageCache::download(const QUrl& url, std::function<void(const QByteArray&)> done, qint64 maxAgeSecs)
{
    const QString hash = QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha1).toHex();
    const QString file = FS::PathCombine(m_cacheDir, hash);
    const QFileInfo info(file);
    if (info.exists() && (maxAgeSecs < 0 || info.lastModified().secsTo(QDateTime::currentDateTime()) < maxAgeSecs)) {
        QFile cached(file);
        if (cached.open(QIODevice::ReadOnly)) {
            done(cached.readAll());
            return;
        }
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, APPLICATION->getUserAgent());
    auto* reply = APPLICATION->network()->get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, file, done = std::move(done)] {
        reply->deleteLater();
        QByteArray data = reply->readAll();
        if (reply->error() == QNetworkReply::NoError && !data.isEmpty() && FS::ensureFilePathExists(file)) {
            QFile cached(file);
            if (cached.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                cached.write(data);
            }
        } else {
            // offline: an old copy is better than nothing
            QFile cached(file);
            data = cached.open(QIODevice::ReadOnly) ? cached.readAll() : QByteArray();
        }
        done(data);
    });
}

void ImageCache::decode(const QString& key, std::function<QByteArray()> read, int maxSize)
{
    m_pending.insert(key);
    auto* watcher = new QFutureWatcher<std::optional<TerminalImage::Image>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, key] {
        watcher->deleteLater();
        m_pending.remove(key);
        if (auto image = watcher->result()) {
            static std::uint32_t s_nextId = 1;
            m_pictures.insert(key, std::make_shared<Picture>(Picture{ s_nextId++, std::move(*image) }));
        } else {
            m_failed.insert(key);
        }
        emit loaded();
    });
    watcher->setFuture(QtConcurrent::run([read = std::move(read), maxSize] { return TerminalImage::decode(read(), maxSize); }));
}
