// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/Result.h"
#include "instances/Instance.h"

namespace content {

enum class Kind { Mod, ResourcePack, ShaderPack, Modpack };

/// <gameDir>/mods, resourcepacks or shaderpacks.
std::filesystem::path folder(const instances::Instance& instance, Kind kind);

/// Where a file came from, from Prism's metadata (<folder>/.index/<slug>.pw.toml, packwiz format).
struct PlatformInfo {
    std::string provider;  ///< "modrinth" or "curseforge"
    std::string projectId;
    std::string versionId;
    std::string slug;
};

struct LocalResource {
    std::filesystem::path file;  ///< the jar/zip/folder, including a ".disabled" suffix when disabled
    Kind kind = Kind::Mod;
    std::string name;     ///< display name (from the metadata, else the file name)
    std::string modId;
    std::string version;
    std::string description;
    std::vector<std::string> authors;
    std::string iconEntry;  ///< icon path inside the archive/folder ("pack.png" for packs); empty = none
    bool enabled = true;
    std::optional<PlatformInfo> platform;
};

/// Reads fabric.mod.json, quilt.mod.json, META-INF/mods.toml, META-INF/neoforge.mods.toml, mcmod.info,
/// pack.mcmeta; files without readable metadata still appear (named after the file). Sorted by name.
core::Result<std::vector<LocalResource>> scan(const instances::Instance& instance, Kind kind);
/// Renames the file to add/remove ".disabled".
core::Status setEnabled(LocalResource& resource, bool enabled);
/// Deletes the file and its .pw.toml.
core::Status remove(const instances::Instance& instance, const LocalResource& resource);
/// The icon's bytes (PNG/JPEG...), or an error when there is none.
core::Result<std::string> iconData(const LocalResource& resource);

}  // namespace content
