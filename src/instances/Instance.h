// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "core/Config.h"
#include "core/Result.h"
#include "meta/PackProfile.h"

namespace instances {

/// One instance directory (<data>/instances/<id>/ with instance.cfg). Thread-safe for settings.
class Instance {
   public:
    static core::Result<std::shared_ptr<Instance>> load(const std::filesystem::path& dir);

    const std::string& id() const { return m_id; }  ///< the directory name
    const std::filesystem::path& dir() const { return m_dir; }
    /// Where the game runs: <dir>/minecraft, or <dir>/.minecraft when only that exists (older instances).
    std::filesystem::path gameDir() const;

    std::string name() const;
    core::Status setName(const std::string& name);

    /// The setting as the game should use it: the instance's own value when the instance overrides it (Prism's
    /// groups: OverrideJavaLocation → JavaPath; OverrideJavaArgs → JvmArgs; OverrideMemory → MinMemAlloc,
    /// MaxMemAlloc, PermGen; OverrideWindow → LaunchMaximized, MinecraftWinWidth, MinecraftWinHeight; keys
    /// without a group, like AutomaticJava or JoinServerOnLaunchAddress, are per-instance only), else the
    /// global setting.
    std::string setting(const std::string& key) const;
    /// Sets an instance value and turns on its Override group (so it takes effect). Saves.
    void setOverride(const std::string& key, std::string value);
    /// Clears the instance's values of a group and turns the override off (back to the global settings). Saves.
    void clearOverride(const std::string& group);
    core::Config& config() { return m_config; }  ///< instance.cfg as stored

    core::Result<meta::PackProfile> profile() const { return meta::PackProfile::load(m_dir); }

    /// "lastLaunchTime" (ms since epoch) and "totalTimePlayed" (seconds), as Prism stores them.
    std::int64_t lastLaunch() const;
    void recordLaunch(std::int64_t startMs, std::int64_t playedSeconds);

   private:
    Instance(std::filesystem::path dir);
    std::filesystem::path m_dir;
    std::string m_id;
    core::Config m_config;
};

}  // namespace instances
