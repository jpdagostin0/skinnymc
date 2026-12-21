// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>

#include "meta/PackProfile.h"

namespace tui {

/// "1.21.4, Fabric 0.16.9": the Minecraft version and the mod loaders with their versions.
std::string versionLine(const meta::PackProfile& profile);
/// The name the UI uses for a loader uid ("Fabric", "NeoForge", ...), else meta's display name.
std::string loaderName(const std::string& uid);

}  // namespace tui
