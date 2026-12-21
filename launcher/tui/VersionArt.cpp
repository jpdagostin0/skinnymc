// SPDX-License-Identifier: GPL-3.0-only
#include "tui/VersionArt.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include "Application.h"
#include "FileSystem.h"

namespace {

const QUrl s_base("https://launchercontent.mojang.com");
constexpr int s_maxSize = 256;
constexpr qint64 s_indexMaxAgeSecs = 24 * 60 * 60;

QNetworkReply* get(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, APPLICATION->getUserAgent());
    return APPLICATION->network()->get(request);
}

}  // namespace

VersionArt::VersionArt(QObject* parent)
    : QObject(parent), m_cacheDir(FS::PathCombine(APPLICATION->dataRoot(), "cache", "patchnotes"))
{}

bool VersionArt::missing(const QString& version) const
{
    return m_failed.contains(version) || (m_indexLoaded && !m_urls.contains(version));
}

const TerminalImage::Image* VersionArt::image(const QString& version)
{
    if (const auto it = m_images.constFind(version); it != m_images.cend()) {
        return it->get();
    }
    if (!m_indexLoaded) {
        loadIndex();
        return nullptr;
    }
    fetch(version);
    return nullptr;
}

void VersionArt::loadIndex()
{
    if (m_indexRequested) {
        return;
    }
    m_indexRequested = true;

    auto parse = [this](const QByteArray& data) {
        const auto entries = QJsonDocument::fromJson(data).object().value("entries").toArray();
        for (const auto& value : entries) {
            const auto entry = value.toObject();
            const auto path = entry.value("image").toObject().value("url").toString();
            if (!path.isEmpty()) {
                m_urls.insert(entry.value("version").toString(), s_base.resolved(QUrl(path)));
            }
        }
        m_indexLoaded = true;
        emit loaded({});
    };

    const QString indexFile = FS::PathCombine(m_cacheDir, "javaPatchNotes.json");
    const QFileInfo info(indexFile);
    if (info.exists() && info.lastModified().secsTo(QDateTime::currentDateTime()) < s_indexMaxAgeSecs) {
        QFile file(indexFile);
        if (file.open(QIODevice::ReadOnly)) {
            parse(file.readAll());
            return;
        }
    }

    auto* reply = get(s_base.resolved(QUrl("/v2/javaPatchNotes.json")));
    connect(reply, &QNetworkReply::finished, this, [this, reply, parse, indexFile] {
        reply->deleteLater();
        QByteArray data = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || data.isEmpty()) {
            // offline: fall back to an old copy if there is one
            QFile file(indexFile);
            data = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        } else if (FS::ensureFilePathExists(indexFile)) {
            QFile file(indexFile);
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                file.write(data);
            }
        }
        parse(data);
    });
}

void VersionArt::fetch(const QString& version)
{
    if (m_pending.contains(version) || m_failed.contains(version)) {
        return;
    }
    const QUrl url = m_urls.value(version);
    if (url.isEmpty()) {
        return;
    }
    m_pending.insert(version);

    const QString cacheFile = FS::PathCombine(m_cacheDir, QFileInfo(url.path()).fileName());
    QFile file(cacheFile);
    if (file.open(QIODevice::ReadOnly)) {
        store(version, file.readAll());
        return;
    }

    auto* reply = get(url);
    connect(reply, &QNetworkReply::finished, this, [this, reply, version, cacheFile] {
        reply->deleteLater();
        const QByteArray data = reply->readAll();
        if (reply->error() == QNetworkReply::NoError && FS::ensureFilePathExists(cacheFile)) {
            QFile file(cacheFile);
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                file.write(data);
            }
        }
        store(version, reply->error() == QNetworkReply::NoError ? data : QByteArray());
    });
}

void VersionArt::store(const QString& version, const QByteArray& data)
{
    m_pending.remove(version);
    if (auto image = TerminalImage::decode(data, s_maxSize)) {
        m_images.insert(version, std::make_shared<TerminalImage::Image>(std::move(*image)));
    } else {
        m_failed.insert(version);
    }
    emit loaded(version);
}
