// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Json.h"
#include "core/Result.h"

namespace meta {

/// A dependency of a component version, from Prism meta ("requires" / "conflicts").
struct Require {
    std::string uid;
    std::string equals;    ///< exact version required, may be empty
    std::string suggests;  ///< version to pick when adding it, may be empty
};

struct Package {
    std::string uid;   ///< "net.minecraft", "net.fabricmc.fabric-loader", ...
    std::string name;  ///< "Minecraft", "Fabric Loader", ...
};

struct VersionEntry {
    std::string uid;
    std::string version;
    std::string type;         ///< "release", "snapshot", "old_beta", ... (may be empty for loaders)
    std::string releaseTime;  ///< ISO 8601
    bool recommended = false;
    std::vector<Require> requirements;
    std::vector<Require> conflicts;
    std::string sha256;  ///< of the version file
};

/// Packages on the meta server (<metaUrl>index.json, cached in <data>/meta/index.json, revalidated hourly).
core::Result<std::vector<Package>> packages(core::Job& job);
/// Versions of \a uid, newest first (<metaUrl><uid>/index.json, cached in <data>/meta/<uid>/index.json).
core::Result<std::vector<VersionEntry>> versions(const std::string& uid, core::Job& job);
/// The version file (<metaUrl><uid>/<version>.json, cached forever in <data>/meta/<uid>/<version>.json and
/// checked against the index's sha256). Works offline from the cache.
core::Result<core::Json> versionFile(const std::string& uid, const std::string& version, core::Job& job);
/// Human name of a component uid ("Minecraft", "Forge", "NeoForge", "Fabric Loader", "Quilt Loader",
/// "LiteLoader", "LWJGL 3", "Intermediary Mappings"); the uid itself for unknown ones.
std::string displayName(const std::string& uid);

/// Mod loader components the UI offers, in this order: NeoForge, Forge, Fabric, Quilt, LiteLoader.
struct Loader {
    std::string uid;       ///< "net.neoforged", "net.minecraftforge", "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader", "com.mumfrey.liteloader"
    std::string name;      ///< "NeoForge", ...
    std::string platformName;  ///< Modrinth/CurseForge loader name: "neoforge", "forge", "fabric", "quilt", "liteloader"
};
const std::vector<Loader>& loaders();

/// The loader version to install for Minecraft \a minecraftVersion: the one marked recommended for it, else the
/// newest whose requirements allow it; an error if there is none.
core::Result<std::string> pickLoaderVersion(const std::string& loaderUid, const std::string& minecraftVersion, core::Job& job);

}  // namespace meta
