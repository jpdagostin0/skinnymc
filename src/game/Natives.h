// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <vector>

#include "core/Result.h"
#include "meta/LaunchProfile.h"

namespace game {

/// Prism's ExtractNatives: empties \a target, then unpacks every natives archive into it, skipping each
/// library's extractExclude prefixes; with Java 8+ ".jnilib" files become ".dylib" (the JNI hack).
core::Status extractNatives(const std::vector<meta::Library>& natives, const std::filesystem::path& target, int javaMajor);

}  // namespace game
