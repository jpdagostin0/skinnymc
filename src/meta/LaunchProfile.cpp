// SPDX-License-Identifier: GPL-3.0-only
#include "meta/LaunchProfile.h"

#include <algorithm>
#include <map>

#include "core/Json.h"
#include "core/Paths.h"
#include "meta/AssetIndexFile.h"
#include "net/Http.h"

namespace meta {

namespace {

/// Prism's AssetUpdateTask::resourceUrl.
constexpr const char* resourceBase = "https://resources.download.minecraft.net/";

bool hasFile(const std::filesystem::path& path, std::int64_t size)
{
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        return false;
    }
    return size < 0 || static_cast<std::int64_t>(std::filesystem::file_size(path, error)) == size;
}

}  // namespace

std::vector<std::filesystem::path> LaunchProfile::classpath() const
{
    std::vector<std::filesystem::path> out;
    auto add = [&](const std::filesystem::path& path) {
        if (!path.empty() && !std::ranges::contains(out, path)) {
            out.push_back(path);
        }
    };
    for (const auto& library : libraries) {
        add(library.path);
    }
    add(mainJar.path);
    return out;
}

core::Status downloadGameFiles(const LaunchProfile& profile, core::Job& job)
{
    // Like Prism's library cache, a present library of the right size is trusted without hashing it again;
    // files without a known size are kept once they exist (Prism keeps them "eternally").
    std::vector<net::Download> downloads;
    std::vector<std::string> missing;
    std::map<std::filesystem::path, bool> seen;
    auto addLibrary = [&](const Library& library) {
        if (library.path.empty() || seen.contains(library.path)) {
            return;
        }
        seen[library.path] = true;
        if (hasFile(library.path, library.size)) {
            return;
        }
        if (library.url.empty()) {
            missing.push_back(library.path.string());
            return;
        }
        downloads.push_back({ library.url, library.path, library.sha1, {}, {}, library.size, {} });
    };
    for (const auto& library : profile.libraries) {
        addLibrary(library);
    }
    for (const auto& library : profile.natives) {
        addLibrary(library);
    }
    for (const auto& library : profile.mavenFiles) {
        addLibrary(library);
    }
    for (const auto& agent : profile.agents) {
        addLibrary(agent.library);
    }
    addLibrary(profile.mainJar);
    if (!missing.empty()) {
        return core::fail("These files are missing and can't be downloaded: " + missing.front() +
                          (missing.size() > 1 ? " and " + std::to_string(missing.size() - 1) + " more." : "."));
    }
    if (!downloads.empty()) {
        SKINNY_TRY(net::downloadAll(std::move(downloads), job, "libraries"));
    }

    if (profile.assets.url.empty()) {
        // "legacy" without an index URL (very old custom setups): nothing Prism could download either
        return {};
    }
    const auto indexPath = assetIndexPath(profile.assets.id);
    SKINNY_TRY(net::downloadAll({ { profile.assets.url, indexPath, profile.assets.sha1, {}, {}, -1, {} } }, job, "asset index"));
    auto index = readAssetIndex(profile.assets.id);
    if (!index) {
        return core::fail(index.error());
    }
    std::vector<net::Download> objects;
    std::map<std::string, bool> queued;
    for (const auto& [name, object] : index->objects) {
        const auto relative = object.hash.substr(0, 2) + "/" + object.hash;
        const auto target = core::paths::assets() / "objects" / relative;
        if (queued.contains(object.hash) || hasFile(target, object.size)) {
            continue;
        }
        queued[object.hash] = true;
        objects.push_back({ resourceBase + relative, target, object.hash, {}, {}, object.size, {} });
    }
    if (!objects.empty()) {
        SKINNY_TRY(net::downloadAll(std::move(objects), job, "assets"));
    }
    return {};
}

}  // namespace meta
