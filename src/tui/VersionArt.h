// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <map>
#include <mutex>
#include <string>

#include "tui/Image.h"

namespace tui {

/// Key art of Minecraft versions, from the launcher's patch notes
/// (https://launchercontent.mojang.com/v2/javaPatchNotes.json, revalidated daily). Thread-safe, never blocks.
class VersionArt {
   public:
    static VersionArt& get();

    /// The picture of \a version; null while loading or when there is none (see missing()).
    const Picture* picture(const std::string& version, int maxSize = 256);
    /// Whether \a version is known to have no picture.
    bool missing(const std::string& version);

    /// Image URLs by version from the patch notes JSON.
    static std::map<std::string, std::string> parseIndex(const std::string& json);

   private:
    VersionArt() = default;
    std::mutex m_mutex;
    bool m_requested = false;
    bool m_loaded = false;
    std::map<std::string, std::string> m_urls;
};

}  // namespace tui
