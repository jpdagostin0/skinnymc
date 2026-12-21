// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>

#include "core/Result.h"
#include "tui/Image.h"

namespace tui {

/// Decoded pictures by key (a URL or "<file>#<entry>"), decoded on worker threads. Lookups never block: they
/// return null until the picture is ready, and the screen is redrawn when it is. Thread-safe.
class ImageCache {
   public:
    static ImageCache& get();

    /// The picture for \a key, decoding what \a read returns (on a worker) the first time.
    const Picture* fromData(const std::string& key, std::function<core::Result<std::string>()> read, int maxSize);
    /// The picture at \a url, downloaded through the disk cache (see download()).
    const Picture* fromUrl(const std::string& url, int maxSize);
    /// Whether \a key couldn't be read or decoded.
    bool failed(const std::string& key) const;

    /// Blocking: the bytes at \a url, kept in <data>/cache/images/<sha1 of the url>; a copy younger than \a maxAge
    /// is used as is, an older one revalidated, and used anyway when offline.
    static core::Result<std::string> download(const std::string& url, std::chrono::seconds maxAge = std::chrono::hours(24 * 30));

   private:
    ImageCache() = default;
    void store(const std::string& key, std::optional<Image> image);

    mutable std::mutex m_mutex;
    std::map<std::string, std::unique_ptr<Picture>> m_pictures;
    std::set<std::string> m_pending;
    std::set<std::string> m_failed;
    std::uint32_t m_nextId = 1;
};

}  // namespace tui
