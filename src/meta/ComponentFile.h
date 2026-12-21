// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>

#include "core/Job.h"
#include "core/Result.h"
#include "meta/VersionFile.h"

namespace meta {

/// <instance>/patches/<uid>.json: a custom version file that replaces the meta file of that component.
std::filesystem::path customPatchPath(const std::filesystem::path& instanceDir, const std::string& uid);

struct LoadedComponent {
    VersionFile file;
    bool custom = false;
};

/// The version file of a component: its custom patch if there is one, else the meta file of \a version.
core::Result<LoadedComponent> loadComponentFile(const std::filesystem::path& instanceDir, const std::string& uid, const std::string& version,
                                                core::Job& job);

}  // namespace meta
