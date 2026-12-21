// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <string>

namespace meta {

/// A Maven coordinate "group:artifact:version[:classifier][@extension]" (Prism's GradleSpecifier).
struct GradleSpecifier {
    std::string raw;
    std::string group;
    std::string artifact;
    std::string version;
    std::string classifier;
    std::optional<std::string> extension;
    bool valid = false;

    static GradleSpecifier parse(const std::string& text);

    std::string serialize() const;
    std::string fileName() const;  ///< "artifact-version[-classifier].ext"
    /// "group/as/dirs/artifact/version/<file>", the file name overridable (MMC-filename).
    std::string toPath(const std::string& fileNameOverride = {}) const;
    /// Same library regardless of version: group, artifact and classifier match.
    bool matchName(const GradleSpecifier& other) const
    {
        return other.artifact == artifact && other.group == group && other.classifier == classifier;
    }
};

}  // namespace meta
