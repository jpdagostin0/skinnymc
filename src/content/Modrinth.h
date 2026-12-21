// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <vector>

#include "content/Remote.h"

namespace content::modrinth {

core::Result<std::vector<Project>> search(const SearchQuery& query, core::Job& job);
core::Result<remote::ProjectInfo> project(const std::string& id, core::Job& job);
core::Result<std::vector<remote::File>> versions(const std::string& projectId, Kind kind, const std::string& minecraftVersion,
                                                 const std::vector<std::string>& loaders, core::Job& job);
/// Versions by id, in the order given; unknown ids are left out.
core::Result<std::vector<remote::File>> versionsById(const std::vector<std::string>& ids, core::Job& job);

/// "1.20 Pre-Release 1" -> "1.20-pre1" and back (Prism's mapMCVersionToModrinth / FromModrinth).
std::string toModrinthVersion(std::string version);
std::string fromModrinthVersion(std::string version);

}  // namespace content::modrinth
