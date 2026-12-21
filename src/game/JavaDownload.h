// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Json.h"
#include "game/Java.h"
#include "core/Result.h"
#include "net/Http.h"

namespace game::java {

/// One entry of a Prism meta Java version file's "runtimes" (net.minecraft.java / net.adoptium.java).
struct Runtime {
    std::string name;          ///< "java-runtime-delta", or the vendor's name for archives
    std::string vendor;
    std::string url;
    std::string downloadType;  ///< "manifest" (Mojang's file list) or "archive"
    std::string packageType;   ///< "jre" / "jdk"
    std::string runtimeOS;     ///< "linux-x64", "mac-os-arm64", ...
    std::string checksumType;  ///< "sha1" / "sha256"
    std::string checksumHash;
    std::string version;       ///< version.name
    int major = 0;
};

/// Prism's SysInfo::getSupportedJavaArchitecture for this machine ("linux-x64", "linux-arm64", ...).
std::string runtimeOS();

/// The runtimes of a Java version file.
std::vector<Runtime> parseRuntimes(const core::Json& versionFile);

/// What installing a Mojang runtime manifest ("files": directories, files with raw sha1/size/executable, links)
/// into \a target takes.
struct ManifestPlan {
    std::vector<std::filesystem::path> directories;
    std::vector<net::Download> downloads;
    std::vector<std::filesystem::path> executables;
    std::vector<std::pair<std::filesystem::path, std::string>> links;  ///< link -> target as given
};
core::Result<ManifestPlan> planManifest(const core::Json& manifest, const std::filesystem::path& target);

/// Downloads \a runtime into <data>/java/<name>/ (removed again on failure) and checks the java in it.
core::Result<Install> installRuntime(const Runtime& runtime, core::Job& job);

}  // namespace game::java
