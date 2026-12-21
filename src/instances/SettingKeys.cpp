// SPDX-License-Identifier: GPL-3.0-only
#include "instances/SettingKeys.h"

#include <algorithm>
#include <map>
#include <utility>

#include "core/Config.h"

namespace instances::settings {

namespace {

using Groups = std::vector<std::pair<std::string_view, std::vector<std::string_view>>>;

// PermGen isn't registered by this tree's launcher/ any more but upstream Prism gates it with OverrideMemory and
// instance.cfg files from Prism carry it.
const Groups& groups()
{
    static const Groups s_groups = {
        { "OverrideJavaLocation",
          { "JavaPath", "IgnoreJavaCompatibility", "JavaSignature", "JavaArchitecture", "JavaRealArchitecture",
            "JavaVersion", "JavaVendor" } },
        { "OverrideJavaArgs", { "JvmArgs" } },
        { "OverrideWindow", { "LaunchMaximized", "MinecraftWinWidth", "MinecraftWinHeight" } },
        { "OverrideMemory", { "MinMemAlloc", "MaxMemAlloc", "PermGen", "LowMemWarning" } },
        { "OverrideConsole", { "LogPrePostOutput" } },
    };
    return s_groups;
}

}  // namespace

std::string gateOf(std::string_view key)
{
    for (const auto& [gate, keys] : groups()) {
        if (std::ranges::find(keys, key) != keys.end()) {
            return std::string(gate);
        }
    }
    return {};
}

std::vector<std::string> groupKeys(std::string_view gate)
{
    for (const auto& [name, keys] : groups()) {
        if (name == gate) {
            return { keys.begin(), keys.end() };
        }
    }
    return {};
}

std::vector<std::string> synonyms(std::string_view key)
{
    static const std::map<std::string_view, std::vector<std::string>> s_synonyms = {
        { "LaunchMaximized", { "MCWindowMaximize" } },  { "MinecraftWinWidth", { "MCWindowWidth" } },
        { "MinecraftWinHeight", { "MCWindowHeight" } }, { "MinMemAlloc", { "MinMemoryAlloc" } },
        { "MaxMemAlloc", { "MaxMemoryAlloc" } },
    };
    const auto it = s_synonyms.find(key);
    return it == s_synonyms.end() ? std::vector<std::string>{} : it->second;
}

bool globalOnly(std::string_view key)
{
    return key == "ConsoleMaxLines" || key == "ConsoleOverflowStop";
}

std::optional<std::string> instanceDefault(std::string_view key)
{
    static const std::map<std::string_view, std::string_view> s_defaults = {
        { "name", "Unnamed Instance" },
        { "linkedInstances", "[]" },
        { "shortcuts", "" },
        { "uuid", "" },
        { "InstanceType", "" },
        { "OverrideConsole", "false" },
        { "ManagedPack", "false" },
        { "ManagedPackType", "" },
        { "ManagedPackID", "" },
        { "ManagedPackName", "" },
        { "ManagedPackVersionID", "" },
        { "ManagedPackVersionName", "" },
        { "ManagedPackURL", "" },
        { "OverrideJavaLocation", "false" },
        { "OverrideJavaArgs", "false" },
        { "AutomaticJava", "false" },
        { "UseLatestMinecraftVersion", "false" },
        { "UseLatestMinecraftVersionType", "release" },
        { "OverrideWindow", "false" },
        { "OverrideMemory", "false" },
        { "JoinServerOnLaunch", "false" },
        { "JoinServerOnLaunchAddress", "" },
        { "JoinWorldOnLaunch", "" },
        { "UseAccountForInstance", "false" },
        { "InstanceAccountId", "" },
        { "GlobalDataPacksEnabled", "false" },
        { "GlobalDataPacksPath", "" },
        { "OverrideModDownloadLoaders", "false" },
        { "ModDownloadLoaders", "[]" },
        { "lastLaunchTime", "0" },
        { "totalTimePlayed", "0" },
        { "lastTimePlayed", "0" },
    };
    const auto it = s_defaults.find(key);
    if (it == s_defaults.end()) {
        return std::nullopt;
    }
    return std::string(it->second);
}

std::string globalDefault(const std::string& key)
{
    if (auto value = core::settingDefault(key); !value.empty()) {
        return value;
    }
    static const std::map<std::string_view, std::string_view> s_missing = {
        { "LowMemWarning", "true" },
        { "ConsoleOverflowStop", "true" },
    };
    const auto it = s_missing.find(key);
    return it == s_missing.end() ? std::string() : std::string(it->second);
}

}  // namespace instances::settings
