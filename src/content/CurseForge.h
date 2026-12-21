// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <vector>

#include "content/Remote.h"

namespace content::curseforge {

/// The API key: the FlameKeyOverride setting, else the built-in one; empty when there is none.
std::string apiKey();
core::Result<std::vector<Project>> search(const SearchQuery& query, core::Job& job);
core::Result<remote::ProjectInfo> project(const std::string& id, core::Job& job);
core::Result<std::vector<remote::File>> versions(const std::string& projectId, Kind kind, const std::string& minecraftVersion,
                                                 const std::vector<std::string>& loaders, core::Job& job);
/// Files by id (one POST /v1/mods/files), in the order given; unknown ids are left out.
core::Result<std::vector<remote::File>> filesById(const std::vector<std::string>& fileIds, core::Job& job);
/// https://www.curseforge.com/minecraft/<section>/<slug>, where users download blocked files by hand.
std::string websiteUrl(Kind kind, const std::string& slug);

}  // namespace content::curseforge
