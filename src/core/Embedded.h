// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <span>
#include <string_view>

#include "core/Result.h"

namespace core::embedded {

/// Files built into the executable: "NewLaunch.jar", "JavaCheck.jar".
std::span<const unsigned char> file(std::string_view name);

/// Writes the embedded file to <data>/cache/jars/<name> (unless an identical copy is there) and returns its path.
Result<std::filesystem::path> extract(std::string_view name);

}  // namespace core::embedded
