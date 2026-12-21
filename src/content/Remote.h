// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "content/Platforms.h"
#include "content/Packwiz.h"
#include "core/Job.h"
#include "core/Result.h"

namespace content::remote {

/// A project with what installing needs beyond the public Project.
struct ProjectInfo {
    Project project;
    std::string side;        ///< packwiz side from Modrinth's client_side/server_side ("client", "server", "both", "")
    std::string websiteUrl;
};

/// A file with what the .pw.toml needs beyond the public FileVersion.
struct File {
    FileVersion version;
    std::string side;  ///< CurseForge's Client/Server game version tags; "" when unknown
    std::string hashFormat;
    std::string hash;
    std::vector<packwiz::Dependency> dependencies;  ///< every relation, with Prism's type names
};

/// \a loaders for mods and modpacks; empty (no filter) for kinds that have no mod loaders.
std::vector<std::string> loaderFilter(Kind kind, const std::vector<std::string>& loaders);
/// Newest first by publication date (ISO 8601 sorts as text).
void sortNewestFirst(std::vector<File>& files);

}  // namespace content::remote
