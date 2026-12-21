// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "core/Result.h"

namespace core::fs {

using path = std::filesystem::path;

Result<std::string> readText(const path& file);  ///< whole file (binary-safe)
Status writeAtomic(const path& file, std::string_view data);  ///< creates parent dirs; temp file + rename
Status ensureDir(const path& dir);
Status copyTree(const path& from, const path& to);  ///< recursive, overwrites files
Status removeAll(const path& p);
/// A file or directory name made from \a name that is safe and unused in \a dir ("My Pack", "My Pack (2)").
path uniqueName(const path& dir, std::string name);
/// \a name with characters that are invalid in file names replaced by "_".
std::string sanitizeName(std::string name);

}  // namespace core::fs
