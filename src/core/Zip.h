// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "core/Result.h"

namespace core::zip {

struct Entry {
    std::string name;  ///< path inside the archive, "/"-separated; directories end with "/"
    std::uint64_t size = 0;
};

Result<std::vector<Entry>> list(const std::filesystem::path& archive);
/// One file's contents; an error if it isn't there.
Result<std::string> read(const std::filesystem::path& archive, const std::string& entry);
/// Extracts the entries \a filter accepts (all if empty) under \a target, at the path \a filter returns
/// (an empty string skips the entry). Refuses entries that would land outside \a target.
Status extract(const std::filesystem::path& archive, const std::filesystem::path& target,
               const std::function<std::string(const std::string& entry)>& filter = {});
/// Writes a new archive with \a files (archive name -> file on disk).
Status create(const std::filesystem::path& archive, const std::vector<std::pair<std::string, std::filesystem::path>>& files);

}  // namespace core::zip
