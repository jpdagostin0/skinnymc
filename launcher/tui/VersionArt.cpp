// SPDX-License-Identifier: GPL-3.0-only
#include "tui/VersionArt.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "tui/ImageCache.h"

namespace {
const QUrl s_base("https://launchercontent.mojang.com");
constexpr qint64 s_indexMaxAgeSecs = 24 * 60 * 60;
}  // namespace

VersionArt::VersionArt(QObject* parent) : QObject(parent)
{
    connect(ImageCache::instance(), &ImageCache::loaded, this, &VersionArt::loaded);
}

bool VersionArt::missing(const QString& version) const
{
    return m_indexLoaded && (!m_urls.contains(version) || ImageCache::instance()->failed(m_urls.value(version).toString()));
}

const TerminalImage::Picture* VersionArt::picture(const QString& version, int maxSize)
{
    if (m_indexLoaded) {
        return ImageCache::instance()->fromUrl(m_urls.value(version), maxSize);
    }
    if (!m_indexRequested) {
        m_indexRequested = true;
        ImageCache::instance()->download(
            s_base.resolved(QUrl("/v2/javaPatchNotes.json")),
            [this](const QByteArray& data) {
                for (const auto& value : QJsonDocument::fromJson(data).object().value("entries").toArray()) {
                    const auto entry = value.toObject();
                    if (const auto path = entry.value("image").toObject().value("url").toString(); !path.isEmpty()) {
                        m_urls.insert(entry.value("version").toString(), s_base.resolved(QUrl(path)));
                    }
                }
                m_indexLoaded = true;
                emit loaded();
            },
            s_indexMaxAgeSecs);
    }
    return nullptr;
}
