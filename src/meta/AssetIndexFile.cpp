// SPDX-License-Identifier: GPL-3.0-only
#include "meta/AssetIndexFile.h"


#include "core/Json.h"
#include "core/Paths.h"
#include "meta/LaunchProfile.h"

namespace meta {

std::filesystem::path assetIndexPath(const std::string& id)
{
    return core::paths::assets() / "indexes" / (id + ".json");
}

core::Result<AssetIndexFile> readAssetIndex(const std::string& id)
{
    auto json = core::readJson(assetIndexPath(id));
    if (!json) {
        return core::fail("Couldn't read the asset index " + id + ": " + json.error());
    }
    if (!json->is_object()) {
        return core::fail("The asset index " + id + " is broken.");
    }
    AssetIndexFile out;
    out.isVirtual = core::value<bool>(*json, "virtual");
    out.mapToResources = core::value<bool>(*json, "map_to_resources");
    if (const auto objects = json->find("objects"); objects != json->end() && objects->is_object()) {
        for (const auto& [name, object] : objects->items()) {
            AssetIndexFile::Object parsed{ core::value<std::string>(object, "hash"), core::value<std::int64_t>(object, "size", -1) };
            if (parsed.hash.size() > 2) {
                out.objects.emplace(name, std::move(parsed));
            }
        }
    }
    return out;
}

core::Result<std::filesystem::path> prepareAssets(const LaunchProfile& profile, const std::filesystem::path& gameDir, core::Job& job)
{
    namespace fs = std::filesystem;
    const auto& id = profile.assets.id;
    const fs::path virtualRoot = core::paths::assets() / "virtual" / id;
    const fs::path resources = gameDir / "resources";
    std::error_code error;
    if (!fs::exists(assetIndexPath(id), error)) {
        // Prism falls back to the virtual folder when the index is missing
        return virtualRoot;
    }
    auto index = readAssetIndex(id);
    if (!index) {
        return core::fail(index.error());
    }
    fs::path target;
    if (index->isVirtual) {
        target = virtualRoot;
    } else if (index->mapToResources) {
        target = resources;
    } else {
        return virtualRoot;
    }

    // Prism's reconstructAssets: copy each present object to its name unless a file is already there
    job.step("assets", "Preparing the assets");
    const auto objects = core::paths::assets() / "objects";
    for (const auto& [name, object] : index->objects) {
        const auto original = objects / object.hash.substr(0, 2) / object.hash;
        const auto destination = target / fs::path(name).relative_path();
        if (!fs::exists(original, error) || fs::exists(destination, error)) {
            continue;
        }
        fs::create_directories(destination.parent_path(), error);
        if (!fs::copy_file(original, destination, fs::copy_options::skip_existing, error)) {
            job.warn("Couldn't copy the asset " + name + ": " + error.message() + ".");
        }
    }
    return target;
}

}  // namespace meta
