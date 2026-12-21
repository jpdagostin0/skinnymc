// SPDX-License-Identifier: GPL-3.0-only
#include "tui/ImageCache.h"

#include "core/Hash.h"
#include "core/Paths.h"
#include "net/Http.h"
#include "tui/App.h"

namespace tui {

ImageCache& ImageCache::get()
{
    static ImageCache s_cache;
    return s_cache;
}

const Picture* ImageCache::fromData(const std::string& key, std::function<core::Result<std::string>()> read, int maxSize)
{
    {
        std::lock_guard lock(m_mutex);
        if (const auto it = m_pictures.find(key); it != m_pictures.end()) {
            return it->second.get();
        }
        if (key.empty() || m_pending.contains(key) || m_failed.contains(key)) {
            return nullptr;
        }
        m_pending.insert(key);
    }
    App::get().spawn([this, key, read = std::move(read), maxSize](std::stop_token stop) {
        auto data = read();
        if (stop.stop_requested()) {
            return;
        }
        store(key, data ? decode(*data, maxSize) : std::nullopt);
    });
    return nullptr;
}

const Picture* ImageCache::fromUrl(const std::string& url, int maxSize)
{
    return fromData(url, [url] { return download(url); }, maxSize);
}

bool ImageCache::failed(const std::string& key) const
{
    std::lock_guard lock(m_mutex);
    return m_failed.contains(key);
}

void ImageCache::store(const std::string& key, std::optional<Image> image)
{
    {
        std::lock_guard lock(m_mutex);
        m_pending.erase(key);
        if (image) {
            m_pictures[key] = std::make_unique<Picture>(Picture{ m_nextId++, std::move(*image) });
        } else {
            m_failed.insert(key);
        }
    }
    App::get().redraw();
}

core::Result<std::string> ImageCache::download(const std::string& url, std::chrono::seconds maxAge)
{
    return net::cachedGet(url, core::paths::cache() / "images" / core::hash::sha1(url), maxAge);
}

}  // namespace tui
