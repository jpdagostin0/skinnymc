// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Result.h"
#include "instances/Instance.h"
#include "meta/LaunchProfile.h"

namespace game::java {

struct Install {
    std::filesystem::path path;  ///< the java executable
    std::string version;         ///< "21.0.5", "1.8.0_432"
    int major = 0;               ///< 8, 17, 21, ...
    std::string arch;            ///< os.arch as Java reports it ("amd64", "aarch64")
    std::string vendor;
    bool is64Bit = true;
};

/// Paths that may be java executables: JAVA_HOME, PATH, /usr/lib/jvm/*, /usr/lib64/jvm/*, /opt/*, ~/.sdkman,
/// ~/.jdks, <data>/java/* (downloaded runtimes) and Prism's java dir. Not checked yet.
std::vector<std::filesystem::path> candidates();

/// Runs the embedded JavaCheck.jar with \a java and parses what it prints. Results are cached in
/// <data>/cache/java-checks.json by path and modification time.
core::Result<Install> check(const std::filesystem::path& java);

/// Every working install among candidates(), newest major first.
std::vector<Install> findAll(core::Job& job);

/// The Java to launch \a instance with: its JavaPath setting when AutomaticJava/AutomaticJavaSwitch is off and a
/// path is set; otherwise an installed Java whose major is in profile.compatibleJavaMajors (newest), else one
/// downloaded (AutomaticJavaDownload) through Prism meta ("net.minecraft.java" for compatibleJavaName, else
/// "net.adoptium.java" for the newest compatible major) into <data>/java/. Remembers the choice in the instance
/// (JavaPath etc. like Prism) when it picked automatically.
core::Result<Install> forInstance(instances::Instance& instance, const meta::LaunchProfile& profile, core::Job& job);

/// Downloads a runtime from Prism meta for \a major (or Mojang's \a runtimeName when not empty) into
/// <data>/java/<name>/ and returns it, checked.
core::Result<Install> download(int major, const std::string& runtimeName, core::Job& job);

}  // namespace game::java
