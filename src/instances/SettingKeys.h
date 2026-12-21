// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// Prism's per-instance setting registry (BaseInstance + MinecraftInstance::loadSpecificSettings): which global
/// settings an instance can override and behind which "Override*" flag, which ones are global-only passthroughs,
/// and the defaults of the instance-only settings.
namespace instances::settings {

/// The "Override*" flag that gates \a key ("OverrideMemory" for "MaxMemAlloc"), or "" if it has none.
std::string gateOf(std::string_view key);
/// The keys behind an "Override*" flag; empty for an unknown flag.
std::vector<std::string> groupKeys(std::string_view gate);
/// Older names Prism still reads for \a key (and removes when it writes the key).
std::vector<std::string> synonyms(std::string_view key);
/// Passthroughs without a gate (ConsoleMaxLines, ConsoleOverflowStop): always the global value.
bool globalOnly(std::string_view key);
/// The registered default of an instance-only setting ("name", "AutomaticJava", "lastLaunchTime", ...).
std::optional<std::string> instanceDefault(std::string_view key);
/// The default of a global setting: core::settingDefault, plus Prism's defaults it doesn't list.
std::string globalDefault(const std::string& key);

}  // namespace instances::settings
