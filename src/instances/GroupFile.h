// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <map>
#include <set>
#include <string>

#include "core/Result.h"

namespace instances {

/// Prism's instgroups.json (formatVersion "1"): group name → {hidden, icon, instances}, plus "ungrouped".hidden.
/// Keeps the collapsed state and icons it doesn't use so Prism sees them unchanged. Not thread-safe (the
/// InstanceList guards it).
class GroupFile {
   public:
    /// Reads \a file, or \a legacyFile (Prism's older place inside the instances folder) when \a file is missing.
    /// A missing or unreadable file gives no groups; only an unreadable existing file is an error.
    core::Status load(const std::filesystem::path& file, const std::filesystem::path& legacyFile);
    core::Status save() const;  ///< to the \a file given to load()

    std::string group(const std::string& id) const;
    void setGroup(const std::string& id, const std::string& group);  ///< "" = ungrouped

   private:
    struct GroupData {
        bool hidden = false;
        std::string icon;
    };
    std::filesystem::path m_file;
    std::map<std::string, std::string> m_groupOf;  ///< instance id → group
    std::map<std::string, GroupData> m_groupData;
    bool m_ungroupedHidden = false;
};

}  // namespace instances
