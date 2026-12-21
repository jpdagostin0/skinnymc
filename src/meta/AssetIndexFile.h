// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

#include "core/Result.h"

namespace meta {

/// A Mojang asset index (assets/indexes/<id>.json), as Prism's AssetsUtils reads it.
struct AssetIndexFile {
    struct Object {
        std::string hash;
        std::int64_t size = -1;
    };
    bool isVirtual = false;       ///< "virtual": objects are copied to assets/virtual/<id>/<name>
    bool mapToResources = false;  ///< "map_to_resources": copied to <game dir>/resources/<name>
    std::map<std::string, Object> objects;
};

std::filesystem::path assetIndexPath(const std::string& id);
core::Result<AssetIndexFile> readAssetIndex(const std::string& id);

}  // namespace meta
