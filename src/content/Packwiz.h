// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/Result.h"

namespace content::packwiz {

/// One dependency as Prism stores it in "x-prismlauncher-dependencies".
struct Dependency {
    std::string addonId;
    std::string type;  ///< "REQUIRED", "OPTIONAL", "INCOMPATIBLE", "EMBEDDED", "TOOL", "INCLUDE", "UNKNOWN"
    std::string version;
};

/// <folder>/.index/<slug>.pw.toml: packwiz's mod format with Prism's x-prismlauncher-* extensions.
struct Entry {
    std::string slug;  ///< the file name without ".pw.toml"
    std::string name;
    std::string filename;
    std::string side;  ///< "client", "server", "both" or ""
    std::vector<std::string> loaders;
    std::vector<std::string> mcVersions;
    std::string releaseType;  ///< "Release", "Beta", "Alpha", "Unknown"
    std::string versionNumber;
    std::vector<Dependency> dependencies;
    bool lockUpdate = false;
    std::string mode;  ///< "url" or "metadata:curseforge"
    std::string url;
    std::string hashFormat;
    std::string hash;
    std::string provider;   ///< "modrinth" or "curseforge"
    std::string projectId;  ///< Modrinth mod-id or CurseForge project-id (as text)
    std::string fileId;     ///< Modrinth version or CurseForge file-id (as text)
};

/// <folder>/.index
std::filesystem::path indexDir(const std::filesystem::path& folder);

/// Reads one .pw.toml; an error when it isn't valid metadata (no [download] or no provider in [update]).
core::Result<Entry> read(const std::filesystem::path& file);
/// Every valid entry of the folder's index.
std::vector<Entry> readAll(const std::filesystem::path& folder);
/// The entry for \a slug (file names compared case-insensitively, as Prism does).
std::optional<Entry> find(const std::filesystem::path& folder, const std::string& slug);
/// The entry of a project, whatever its slug.
std::optional<Entry> findByProject(const std::filesystem::path& folder, const std::string& provider, const std::string& projectId);

/// The TOML text Prism writes for \a entry.
std::string serialize(const Entry& entry);
/// Writes <folder>/.index/<slug>.pw.toml, replacing a file of the same slug in any letter case.
core::Status write(const std::filesystem::path& folder, const Entry& entry);
/// Deletes the entry's file (any letter case); missing is fine.
core::Status remove(const std::filesystem::path& folder, const std::string& slug);

}  // namespace content::packwiz
