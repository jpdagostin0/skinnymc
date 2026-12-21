// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Result.h"

namespace meta {

/// A library as the game needs it, with rules already applied for this OS and architecture.
struct Library {
    std::string name;  ///< Maven coordinate "group:artifact:version[:classifier][@ext]"
    std::string url;   ///< where to download it (empty: must exist locally)
    std::string sha1;
    std::int64_t size = -1;
    std::filesystem::path path;  ///< absolute; under paths::libraries() or the instance's libraries/ folder
    bool native = false;         ///< a natives archive to extract before launch
    std::vector<std::string> extractExclude;  ///< path prefixes not to extract (e.g. "META-INF/")
};

struct Agent {
    Library library;
    std::string argument;  ///< appended as -javaagent:<path>=<argument> (empty: none)
};

struct AssetIndex {
    std::string id;
    std::string url;
    std::string sha1;
    std::int64_t totalSize = -1;
};

/// Everything needed to launch, merged from the instance's components in order (Prism's LaunchProfile).
struct LaunchProfile {
    std::string minecraftVersion;
    std::string mainClass;
    std::string appletClass;
    std::string minecraftArguments;  ///< with ${...} placeholders (Prism meta keeps the legacy single-string form)
    std::vector<std::string> jvmArgs;  ///< "+jvmArgs" of all components
    std::vector<std::string> tweakers;
    std::set<std::string> traits;  ///< "legacyLaunch", "noapplet", "texturepacks", "legacyFML", "FirstThreadOnMacOS", ...
    Library mainJar;               ///< the client jar
    std::vector<Library> libraries;   ///< classpath, in order (the main jar is added last by classpath())
    std::vector<Library> natives;     ///< archives to extract into the natives folder
    std::vector<Library> mavenFiles;  ///< downloaded, not on the classpath (e.g. Forge installer data)
    std::vector<Agent> agents;
    std::vector<std::filesystem::path> jarMods;  ///< instance jar mods, applied to the main jar
    AssetIndex assets;
    std::vector<int> compatibleJavaMajors;  ///< e.g. {21}; empty = any
    std::string compatibleJavaName;         ///< Mojang runtime name, e.g. "java-runtime-delta"
    std::vector<std::string> problems;      ///< warnings for the user

    /// Library paths then the main jar, without duplicates.
    std::vector<std::filesystem::path> classpath() const;
};

/// Downloads what \a profile needs that's missing or damaged: libraries, natives, maven files, agents, the main
/// jar, the asset index and objects (also the legacy "virtual"/"resources" copies for old versions).
core::Status downloadGameFiles(const LaunchProfile& profile, core::Job& job);

/// The assets directory the game gets as ${game_assets} / ${assets_root} (handles legacy and virtual indexes;
/// copies objects into place for those).
core::Result<std::filesystem::path> prepareAssets(const LaunchProfile& profile, const std::filesystem::path& gameDir, core::Job& job);

}  // namespace meta
