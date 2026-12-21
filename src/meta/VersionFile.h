// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/Json.h"
#include "core/Result.h"
#include "meta/GradleSpecifier.h"
#include "meta/LaunchProfile.h"
#include "meta/Meta.h"

namespace meta {

/// The OS and architecture rules and native classifiers are matched against (Prism's RuntimeContext).
struct RuntimeContext {
    std::string system;  ///< "linux", "osx", "windows"
    std::string arch;    ///< "x86_64", "x86", "arm64", "arm32"
    bool is64Bit = true;

    static RuntimeContext current();
    std::string classifier() const { return system + "-" + arch; }
    /// Mojang only knew x86 and x86_64; there a bare OS name also matches.
    bool isLegacyArch() const { return arch == "x86_64" || arch == "x86"; }
    bool classifierMatches(const std::string& target) const
    {
        return target == classifier() || (isLegacyArch() && target == system);
    }
};

struct DownloadInfo {
    std::string url;
    std::string sha1;
    std::int64_t size = -1;
};

/// A library entry of a version file as written (OneSixVersionFormat / MojangVersionFormat), rules not applied.
struct LibrarySpec {
    GradleSpecifier name;
    std::string repositoryUrl;  ///< "url"
    std::string absoluteUrl;    ///< "MMC-absoluteUrl"
    std::string hint;           ///< "MMC-hint": "local", "always-stale"
    std::string fileName;       ///< "MMC-filename"
    std::vector<std::string> extractExcludes;
    std::map<std::string, std::string> natives;  ///< OS (or OS-arch) -> classifier, may contain ${arch}
    struct Rule {
        bool allow = false;
        std::optional<std::string> os;
    };
    std::vector<Rule> rules;
    bool hasDownloads = false;
    std::optional<DownloadInfo> artifact;
    std::map<std::string, DownloadInfo> classifiers;

    bool isNative() const { return !natives.empty(); }
    bool isActive(const RuntimeContext& context) const;
    /// The native classifier for this platform ("" if there is none).
    std::string compatibleNative(const RuntimeContext& context) const;
    /// The library as it is used: path, URL, checksum; \a instanceDir resolves "local" libraries.
    Library resolve(const RuntimeContext& context, const std::filesystem::path& instanceDir) const;
};

/// One component's version file (a Prism meta file or a custom patch), parsed.
struct VersionFile {
    std::string uid;
    std::string name;
    std::string version;
    std::string type;
    std::string minecraftVersion;  ///< "id"
    std::string mainClass;
    std::string appletClass;
    std::string minecraftArguments;
    std::optional<AssetIndex> assetIndex;
    std::vector<std::string> tweakers;
    std::vector<std::string> jvmArgs;
    std::set<std::string> traits;
    std::vector<LibrarySpec> libraries;
    std::vector<LibrarySpec> mavenFiles;
    std::vector<LibrarySpec> jarMods;
    std::vector<std::pair<LibrarySpec, std::string>> agents;
    std::optional<LibrarySpec> mainJar;
    std::vector<int> compatibleJavaMajors;
    std::string compatibleJavaName;
    std::vector<Require> requirements;
    std::vector<Require> conflicts;
    bool isVolatile = false;
    std::vector<std::string> problems;  ///< errors that make the component unusable
    std::vector<std::string> warnings;
};

/// Parses a version file; \a what names it in error messages.
core::Result<VersionFile> parseVersionFile(const core::Json& json, const std::string& what);

/// Merges \a file into \a profile (Prism's VersionFile::applyTo + LaunchProfile::apply*).
void applyVersionFile(const VersionFile& file, LaunchProfile& profile, const RuntimeContext& context, const std::filesystem::path& instanceDir);

}  // namespace meta
