// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "core/Process.h"
#include "core/Result.h"
#include "game/Java.h"

namespace game::java {

/// Parses what JavaCheck.jar prints (key=value lines: os.arch, java.version, java.vendor) like Prism's
/// JavaChecker; \a java is stored as the install's path.
core::Result<Install> parseCheckOutput(std::string_view output, const std::filesystem::path& java);

/// The major version in a java.version string: "1.8.0_432" -> 8, "21.0.5" -> 21, "17" -> 17; 0 if unknown.
int majorOf(std::string_view version);

/// The java executable \a program resolves to: as is if it contains a "/", else looked up in PATH. Empty if
/// it isn't there.
std::filesystem::path resolveExecutable(const std::string& program);

/// Prism's CleanEnviroment(): variables that make Java misbehave are removed from what a child inherits.
void cleanEnvironment(core::ProcessOptions& options);

}  // namespace game::java
