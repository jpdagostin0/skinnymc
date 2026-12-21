// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>

namespace core::platform {

std::string osName();      ///< Mojang's rule names: "linux", "osx", "windows"
std::string archName();    ///< "x86_64", "x86", "arm64", "arm32" (Prism's names)
bool is64Bit();
int totalMemoryMiB();
int defaultMaxJvmMemMiB();  ///< Prism's default: a quarter of RAM, between 512 and 4096 (rounded)
std::filesystem::path executablePath();
std::string hostname();

}  // namespace core::platform
