// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace content::imports {

enum class PackType { Modrinth, CurseForge, Prism, Packwiz };

/// A file the pack puts into the game directory.
struct PlannedFile {
    std::string path;               ///< relative to the game directory, "/"-separated, checked to stay inside it
    std::vector<std::string> urls;  ///< tried in order; empty = blocked on CurseForge (see websiteUrl, localSource)
    std::string sha1;
    std::string sha256;
    std::string sha512;
    std::int64_t size = -1;
    std::string websiteUrl;                    ///< where the user can download a blocked file by hand
    std::filesystem::path localSource;         ///< a blocked file found on disk, copied instead of downloaded
};

/// A CurseForge file still to look up (modpack manifests and packwiz "metadata:curseforge" entries).
struct CurseFileRef {
    std::string projectId;
    std::string fileId;
    bool required = true;
    std::string folder;    ///< target folder; empty = from the project's class (mods, resourcepacks, ...)
    std::string fileName;  ///< empty = the API's file name
};

/// Prism's ManagedPack* instance settings.
struct ManagedPack {
    std::string type;  ///< "modrinth" or "flame"
    std::string id;
    std::string name;
    std::string versionId;
    std::string versionName;
};

/// What importing a pack will do; made from the pack alone so it can be checked before anything is created.
struct Plan {
    PackType type = PackType::Modrinth;
    std::string name;     ///< the pack's name (the instance name unless the user gives one)
    std::string version;  ///< the pack's version name, may be empty
    /// (uid, version) for the pack profile, Minecraft first; an empty loader version means "pick the
    /// recommended one" (CurseForge's "recommended").
    std::vector<std::pair<std::string, std::string>> components;
    std::vector<PlannedFile> files;
    std::vector<CurseFileRef> curseFiles;  ///< resolved into files by resolveCurseFiles()
    /// Archive folders copied onto the game directory, in this order ("overrides", "client-overrides").
    std::vector<std::string> overrides;
    std::string root;  ///< Prism/MultiMC: the archive folder holding instance.cfg ("" = top level)
    std::optional<ManagedPack> managed;
    std::string indexFolder;  ///< instance subfolder keeping the manifest and override lists ("mrpack", "flame")
    std::string indexName;    ///< the manifest's file name there
    std::string indexText;    ///< the manifest itself
    std::vector<std::string> warnings;
};

/// Whether \a path is relative and stays inside the folder it is relative to.
bool staysInside(const std::string& path);

}  // namespace content::imports
