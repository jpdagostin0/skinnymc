// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>
#include <string>

#include "content/Platforms.h"
#include "core/Job.h"
#include "core/Result.h"
#include "instances/Instance.h"

namespace content {

/// Imports an instance from a local path or an http(s) URL: a Modrinth pack (.mrpack), a CurseForge modpack
/// zip (manifest.json; files fetched through the CurseForge API, blocked ones looked up in the DownloadsDir
/// setting / ~/Downloads and otherwise reported), a Prism/MultiMC instance zip (instance.cfg), or a packwiz
/// pack (a pack.toml URL). Creates the instance (named after the pack unless \a name is given), resolves its
/// components and downloads the pack's files. On failure nothing is left behind.
core::Result<std::shared_ptr<instances::Instance>> importInstance(const std::string& source, core::Job& job,
                                                                  const std::string& name = {});

/// Installs a modpack found with search() (Kind::Modpack): downloads \a version's file and imports it.
core::Result<std::shared_ptr<instances::Instance>> installModpack(const Project& project, const FileVersion& version,
                                                                  core::Job& job);

}  // namespace content
