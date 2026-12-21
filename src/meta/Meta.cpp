// SPDX-License-Identifier: GPL-3.0-only
#include "meta/Meta.h"

#include <chrono>
#include <map>
#include <mutex>
#include <optional>

#include "core/BuildInfo.h"
#include "core/Config.h"
#include "core/Fs.h"
#include "core/Hash.h"
#include "core/Paths.h"
#include "meta/MetaJson.h"
#include "net/Http.h"

namespace meta {

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::chrono::hours indexMaxAge{ 1 };

struct CachedVersions {
    Clock::time_point loaded;
    std::vector<VersionEntry> versions;
};

std::mutex s_mutex;
std::map<std::string, CachedVersions> s_versions;

std::string baseUrl()
{
    std::string url = core::globalConfig().getString("MetaURLOverride");
    if (url.empty()) {
        url = core::build::metaUrl;
    }
    if (!url.empty() && url.back() != '/') {
        url += '/';
    }
    return url;
}

}  // namespace

core::Result<std::vector<Package>> packages(core::Job& job)
{
    auto text = net::cachedGet(baseUrl() + "index.json", core::paths::meta() / "index.json", indexMaxAge, &job);
    if (!text) {
        return core::fail("Couldn't load the list of components: " + text.error());
    }
    auto json = core::parseJson(*text, "the meta index");
    if (!json) {
        return core::fail(json.error());
    }
    const auto list = json->find("packages");
    if (list == json->end() || !list->is_array()) {
        return core::fail("The meta index has no package list.");
    }
    std::vector<Package> out;
    for (const auto& entry : *list) {
        Package package{ core::value<std::string>(entry, "uid"), core::value<std::string>(entry, "name") };
        if (!package.uid.empty()) {
            out.push_back(std::move(package));
        }
    }
    return out;
}

core::Result<std::vector<VersionEntry>> versions(const std::string& uid, core::Job& job)
{
    {
        std::lock_guard lock(s_mutex);
        if (const auto it = s_versions.find(uid); it != s_versions.end() && Clock::now() - it->second.loaded < indexMaxAge) {
            return it->second.versions;
        }
    }
    auto text = net::cachedGet(baseUrl() + uid + "/index.json", core::paths::meta() / uid / "index.json", indexMaxAge, &job);
    if (!text) {
        return core::fail("Couldn't load the versions of " + displayName(uid) + ": " + text.error());
    }
    auto json = core::parseJson(*text, "the version list of " + displayName(uid));
    if (!json) {
        return core::fail(json.error());
    }
    const auto list = json->find("versions");
    if (list == json->end() || !list->is_array()) {
        return core::fail("The version list of " + displayName(uid) + " is broken.");
    }
    std::vector<VersionEntry> out;
    out.reserve(list->size());
    for (const auto& entry : *list) {
        VersionEntry version;
        version.uid = uid;
        version.version = core::value<std::string>(entry, "version");
        version.type = core::value<std::string>(entry, "type");
        version.releaseTime = core::value<std::string>(entry, "releaseTime");
        version.recommended = core::value<bool>(entry, "recommended");
        version.requirements = parseRequires(entry, "requires");
        version.conflicts = parseRequires(entry, "conflicts");
        version.sha256 = core::value<std::string>(entry, "sha256");
        if (!version.version.empty()) {
            out.push_back(std::move(version));
        }
    }
    std::lock_guard lock(s_mutex);
    s_versions[uid] = { Clock::now(), out };
    return out;
}

core::Result<core::Json> versionFile(const std::string& uid, const std::string& version, core::Job& job)
{
    const auto file = core::paths::meta() / uid / (version + ".json");
    const std::string what = displayName(uid) + " " + version;

    // The index may be unreachable (offline without a cache); a cached file is then trusted as is.
    std::string expected;
    bool listed = false;
    if (auto list = versions(uid, job)) {
        for (const auto& entry : *list) {
            if (entry.version == version) {
                expected = entry.sha256;
                listed = true;
                break;
            }
        }
    }

    std::optional<std::string> cached;
    std::error_code error;
    if (std::filesystem::is_regular_file(file, error)) {
        if (auto text = core::fs::readText(file)) {
            cached = std::move(*text);
        }
    }
    if (cached && (expected.empty() || core::hash::sha256(*cached) == expected)) {
        return core::parseJson(*cached, "the metadata of " + what);
    }

    auto text = net::get(baseUrl() + uid + "/" + version + ".json", {}, &job);
    if (!text) {
        if (cached) {
            job.warn("Couldn't update the metadata of " + what + "; using the cached copy.");
            return core::parseJson(*cached, "the metadata of " + what);
        }
        if (!listed) {
            return core::fail("Couldn't find " + what + " on the metadata server: " + text.error());
        }
        return core::fail("Couldn't download the metadata of " + what + ": " + text.error());
    }
    if (!expected.empty() && core::hash::sha256(*text) != expected) {
        return core::fail("The downloaded metadata of " + what + " is damaged (wrong checksum).");
    }
    auto json = core::parseJson(*text, "the metadata of " + what);
    if (!json) {
        return json;
    }
    if (auto written = core::fs::writeAtomic(file, *text); !written) {
        job.warn("Couldn't cache the metadata of " + what + ": " + written.error());
    }
    return json;
}

std::string displayName(const std::string& uid)
{
    static const std::map<std::string, std::string> s_names = {
        { "net.minecraft", "Minecraft" },
        { "net.minecraftforge", "Forge" },
        { "net.neoforged", "NeoForge" },
        { "net.fabricmc.fabric-loader", "Fabric Loader" },
        { "net.fabricmc.intermediary", "Intermediary Mappings" },
        { "org.quiltmc.quilt-loader", "Quilt Loader" },
        { "org.quiltmc.hashed", "Hashed Mappings" },
        { "com.mumfrey.liteloader", "LiteLoader" },
        { "org.lwjgl", "LWJGL 2" },
        { "org.lwjgl3", "LWJGL 3" },
        { "net.minecraft.java", "Java Runtimes" },
    };
    const auto it = s_names.find(uid);
    return it == s_names.end() ? uid : it->second;
}

const std::vector<Loader>& loaders()
{
    static const std::vector<Loader> s_loaders = {
        { "net.neoforged", "NeoForge", "neoforge" },
        { "net.minecraftforge", "Forge", "forge" },
        { "net.fabricmc.fabric-loader", "Fabric", "fabric" },
        { "org.quiltmc.quilt-loader", "Quilt", "quilt" },
        { "com.mumfrey.liteloader", "LiteLoader", "liteloader" },
    };
    return s_loaders;
}

core::Result<std::string> pickLoaderVersion(const std::string& loaderUid, const std::string& minecraftVersion, core::Job& job)
{
    auto list = versions(loaderUid, job);
    if (!list) {
        return core::fail(list.error());
    }
    // Prism's rule (tui/MetaVersions.cpp): versions without a Minecraft requirement (Fabric, Quilt) fit any.
    const VersionEntry* firstCompatible = nullptr;
    for (const auto& version : *list) {
        bool fits = true;
        for (const auto& require : version.requirements) {
            if (require.uid == "net.minecraft" && require.equals != minecraftVersion) {
                fits = false;
            }
        }
        if (!fits) {
            continue;
        }
        if (version.recommended) {
            return version.version;
        }
        if (!firstCompatible) {
            firstCompatible = &version;
        }
    }
    if (!firstCompatible) {
        return core::fail("There is no " + displayName(loaderUid) + " version for Minecraft " + minecraftVersion + ".");
    }
    return firstCompatible->version;
}

}  // namespace meta
