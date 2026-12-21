// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "content/Resources.h"
#include "core/Job.h"
#include "core/Result.h"
#include "instances/Instance.h"

namespace content {

enum class Provider { Modrinth, CurseForge };
std::string providerName(Provider provider);  ///< "Modrinth", "CurseForge"
/// Whether a CurseForge API key is available (built in, or the FlameKeyOverride setting).
bool curseForgeAvailable();

struct SearchQuery {
    Provider provider = Provider::Modrinth;
    Kind kind = Kind::Mod;
    std::string text;
    std::string minecraftVersion;      ///< empty: any
    std::vector<std::string> loaders;  ///< platform loader names; empty: any (only used for mods and modpacks)
    int offset = 0;
    int limit = 25;
};

struct Project {
    Provider provider = Provider::Modrinth;
    std::string id;
    std::string slug;
    std::string name;
    std::string summary;
    std::string author;
    std::string iconUrl;
    std::int64_t downloads = 0;
};

struct Dependency {
    std::string projectId;
    std::string versionId;  ///< may be empty
    bool required = false;
};

struct FileVersion {
    Provider provider = Provider::Modrinth;
    std::string id;
    std::string projectId;
    std::string name;
    std::string versionNumber;
    std::string fileName;
    std::string url;  ///< empty for CurseForge files whose authors block third-party downloads
    std::string sha1;
    std::string sha512;
    std::int64_t size = 0;
    std::vector<std::string> minecraftVersions;
    std::vector<std::string> loaders;
    std::vector<Dependency> dependencies;
    std::string releaseType;  ///< "release", "beta", "alpha"
    std::string date;         ///< ISO 8601
};

core::Result<std::vector<Project>> search(const SearchQuery& query, core::Job& job);
core::Result<Project> project(Provider provider, const std::string& id, core::Job& job);
/// Files of a project that fit \a minecraftVersion and \a loaders (empty = no filter), newest first.
core::Result<std::vector<FileVersion>> versions(Provider provider, const std::string& projectId, Kind kind,
                                                const std::string& minecraftVersion, const std::vector<std::string>& loaders,
                                                core::Job& job);

/// Specific files by (projectId, fileId) pairs, in that order (CurseForge: one POST /v1/mods/files; Modrinth:
/// GET /v2/versions?ids=...); missing ones are left out. For modpack manifests.
core::Result<std::vector<FileVersion>> files(Provider provider, const std::vector<std::pair<std::string, std::string>>& projectAndFileIds,
                                             core::Job& job);

/// Installs \a version (default: the newest compatible release, else beta, else alpha) of \a project into the
/// instance's folder for \a kind, replacing an older file of the same project, writes the .pw.toml metadata
/// (Prism's format) and, for mods, installs required dependencies that aren't there yet (recursively, unless
/// ModDependenciesDisabled). Reports each file to \a job.
core::Status install(const instances::Instance& instance, const Project& project, Kind kind, core::Job& job,
                     std::optional<FileVersion> version = std::nullopt);

}  // namespace content
