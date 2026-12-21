// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "content/Platforms.h"
#include "content/import/Plan.h"
#include "core/Job.h"
#include "core/Result.h"

namespace content::imports {

/// A Modrinth pack's modrinth.index.json (format 1): Minecraft and loaders from "dependencies", the files
/// the client needs (env.client != "unsupported"; optional ones too, as Prism installs them by default),
/// "overrides" then "client-overrides". Fails on paths leaving the game directory.
core::Result<Plan> planModrinth(std::string_view indexJson);

/// A CurseForge pack's manifest.json (minecraftModpack, version 1): Minecraft, the loader from
/// modLoaders ("forge-47.2.0", "neoforge-...", "fabric-...", "quilt-..."), the files to look up and the
/// overrides folder.
core::Result<Plan> planCurseForge(std::string_view manifestJson);

/// What resolving needs to know about a CurseForge project.
struct CurseProject {
    int classId = 0;  ///< 6 mods, 12 resource packs, 6552 shader packs, 17 worlds, 6945 data packs
    std::string websiteUrl;
};

/// The folder in the game directory for a CurseForge class id (Prism's FileResolvingTask): saves,
/// datapacks, resourcepacks, shaderpacks, else mods.
std::string curseFolder(int classId);

/// Turns plan.curseFiles into plan.files using the API's \a files and \a projects (by project id). Files
/// without a download URL are kept with an empty url list and their download page in websiteUrl.
core::Status resolveCurseFiles(Plan& plan, const std::vector<FileVersion>& files,
                               const std::map<std::string, CurseProject>& projects);

/// Looks up plan.curseFiles on CurseForge (content::files() plus the projects' classes) and resolves them.
core::Status resolveCurseForge(Plan& plan, core::Job& job);

/// Finds each blocked file (no URL) by name in \a dirs (checking its sha1 when known) and sets its
/// localSource; fails listing the missing ones with their download pages.
core::Status locateBlockedFiles(Plan& plan, const std::vector<std::filesystem::path>& dirs);

/// Where blocked CurseForge files are looked for: the DownloadsDir setting, then ~/Downloads.
std::vector<std::filesystem::path> downloadDirs();

/// Reads a packwiz pack: pack.toml at \a packLocation (an http(s) URL or a local path), its index and the
/// .pw.toml metafiles, all fetched through \a fetch. Client-side files only; "metadata:curseforge" entries go to
/// plan.curseFiles.
using Fetch = std::function<core::Result<std::string>(const std::string& location)>;
core::Result<Plan> planPackwiz(const std::string& packLocation, const Fetch& fetch, core::Job& job);

/// A Prism/MultiMC instance zip whose instance.cfg is at \a root inside \a archive: the name from
/// instance.cfg; components only for instances older than mmc-pack.json (IntendedVersion etc.).
core::Result<Plan> planPrism(const std::filesystem::path& archive, const std::string& root);

}  // namespace content::imports
