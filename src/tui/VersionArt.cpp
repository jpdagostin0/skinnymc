// SPDX-License-Identifier: GPL-3.0-only
#include "tui/VersionArt.h"

#include "core/Json.h"
#include "tui/App.h"
#include "tui/ImageCache.h"

namespace tui {

namespace {
constexpr const char* s_base = "https://launchercontent.mojang.com";
}  // namespace

VersionArt& VersionArt::get()
{
    static VersionArt s_art;
    return s_art;
}

std::map<std::string, std::string> VersionArt::parseIndex(const std::string& text)
{
    std::map<std::string, std::string> urls;
    auto json = core::parseJson(text, "the patch notes");
    if (!json || !json->is_object() || !json->contains("entries") || !(*json)["entries"].is_array()) {
        return urls;
    }
    for (const auto& entry : (*json)["entries"]) {
        if (!entry.is_object() || !entry.contains("version") || !entry["version"].is_string()) {
            continue;
        }
        const auto image = entry.value("image", core::Json::object());
        if (!image.is_object() || !image.contains("url") || !image["url"].is_string()) {
            continue;
        }
        std::string url = image["url"].get<std::string>();
        if (url.empty()) {
            continue;
        }
        if (url.starts_with("/")) {
            url = s_base + url;
        }
        urls.emplace(entry["version"].get<std::string>(), url);
    }
    return urls;
}

const Picture* VersionArt::picture(const std::string& version, int maxSize)
{
    std::string url;
    {
        std::lock_guard lock(m_mutex);
        if (!m_loaded) {
            if (!m_requested) {
                m_requested = true;
                App::get().spawn([this](std::stop_token) {
                    auto data = ImageCache::download(std::string(s_base) + "/v2/javaPatchNotes.json", std::chrono::hours(24));
                    auto urls = data ? parseIndex(*data) : std::map<std::string, std::string>{};
                    {
                        std::lock_guard lock(m_mutex);
                        m_urls = std::move(urls);
                        m_loaded = true;
                    }
                    App::get().redraw();
                });
            }
            return nullptr;
        }
        const auto it = m_urls.find(version);
        if (it == m_urls.end()) {
            return nullptr;
        }
        url = it->second;
    }
    return ImageCache::get().fromUrl(url, maxSize);
}

bool VersionArt::missing(const std::string& version)
{
    std::string url;
    {
        std::lock_guard lock(m_mutex);
        if (!m_loaded) {
            return false;
        }
        const auto it = m_urls.find(version);
        if (it == m_urls.end()) {
            return true;
        }
        url = it->second;
    }
    return ImageCache::get().failed(url);
}

}  // namespace tui
