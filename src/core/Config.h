// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <mutex>
#include <string>

#include "core/Ini.h"

namespace core {

/// Typed settings over an Ini file with defaults. Thread-safe. Booleans are "true"/"false", numbers decimal,
/// as Prism writes them. Changes are saved on save() (and by setters, which save immediately).
class Config {
   public:
    Config() = default;
    explicit Config(std::filesystem::path file);

    /// Points the config at \a file (for the global config, once the data directory is known).
    void setFile(std::filesystem::path file) { m_file = std::move(file); }
    Status load();
    Status save() const;

    std::string getString(const std::string& key) const;  ///< the value, else the registered default, else ""
    int getInt(const std::string& key) const;
    bool getBool(const std::string& key) const;
    bool has(const std::string& key) const;  ///< explicitly set in the file

    void set(const std::string& key, std::string value);  ///< and save
    void setInt(const std::string& key, int value) { set(key, std::to_string(value)); }
    void setBool(const std::string& key, bool value) { set(key, value ? "true" : "false"); }
    void reset(const std::string& key);  ///< back to the default (removes the key), and save

    const std::filesystem::path& file() const { return m_file; }

   private:
    std::filesystem::path m_file;
    mutable std::mutex m_mutex;
    Ini m_ini;
};

/// Default of a global setting (Prism's names: MaxMemAlloc, MinMemAlloc, JvmArgs, JavaPath, MinecraftWinWidth,
/// MinecraftWinHeight, LaunchMaximized, AutomaticJavaSwitch, AutomaticJavaDownload, NumberOfConcurrentDownloads,
/// RequestTimeout, MetaURLOverride, FlameKeyOverride, ModrinthToken, UserAgentOverride, LastOfflinePlayerName,
/// SelectedInstance, InstanceDir, DownloadsDir, ...). Empty for unknown keys.
std::string settingDefault(const std::string& key);

/// <data>/skinnymc.cfg, loaded by paths::init's caller (main) with loadGlobalConfig().
Config& globalConfig();
Status loadGlobalConfig();

}  // namespace core
