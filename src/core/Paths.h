// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <optional>

#include "core/Result.h"

namespace core::paths {

namespace fs = std::filesystem;

/// Picks the data directory: \a dirOption (--dir; "." = current directory), else $SKINNYMC_DATA_DIR, else
/// $XDG_DATA_HOME/SkinnyMC (default ~/.local/share/SkinnyMC). Creates it. Call once at start-up.
Status init(const std::optional<fs::path>& dirOption);

const fs::path& data();
fs::path instances();  ///< <data>/instances, or the global setting InstanceDir if set (relative to data)
fs::path libraries();  ///< <data>/libraries
fs::path assets();     ///< <data>/assets
fs::path meta();       ///< <data>/meta (Prism meta JSON files)
fs::path cache();      ///< <data>/cache
fs::path java();       ///< <data>/java (downloaded runtimes)
fs::path logs();       ///< <data>/logs
fs::path config();     ///< <data>/skinnymc.cfg
fs::path accounts();   ///< <data>/accounts.json

}  // namespace core::paths
