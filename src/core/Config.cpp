// SPDX-License-Identifier: GPL-3.0-only
#include "core/Config.h"

#include <charconv>
#include <unordered_map>

#include "core/Paths.h"
#include "core/Platform.h"

namespace core {

Config::Config(std::filesystem::path file) : m_file(std::move(file)) {}

Status Config::load()
{
    auto ini = Ini::load(m_file);
    if (!ini) {
        return fail(ini.error());
    }
    std::lock_guard lock(m_mutex);
    m_ini = std::move(*ini);
    return {};
}

Status Config::save() const
{
    std::lock_guard lock(m_mutex);
    return m_ini.save(m_file);
}

std::string Config::getString(const std::string& key) const
{
    std::lock_guard lock(m_mutex);
    if (auto value = m_ini.get(key)) {
        return *value;
    }
    return settingDefault(key);
}

int Config::getInt(const std::string& key) const
{
    const auto text = getString(key);
    int value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

bool Config::getBool(const std::string& key) const
{
    const auto text = getString(key);
    return text == "true" || text == "1";
}

bool Config::has(const std::string& key) const
{
    std::lock_guard lock(m_mutex);
    return m_ini.get(key).has_value();
}

void Config::set(const std::string& key, std::string value)
{
    {
        std::lock_guard lock(m_mutex);
        m_ini.set(key, std::move(value));
    }
    (void)save();
}

void Config::reset(const std::string& key)
{
    {
        std::lock_guard lock(m_mutex);
        m_ini.remove(key);
    }
    (void)save();
}

std::string settingDefault(const std::string& key)
{
    static const std::unordered_map<std::string, std::string> s_defaults = {
        { "NumberOfConcurrentDownloads", "6" },
        { "NetworkRetryLimit", "2" },
        { "RequestTimeout", "15" },
        { "ConsoleMaxLines", "100000" },
        { "InstanceDir", "instances" },
        { "LaunchMaximized", "false" },
        { "MinecraftWinWidth", "854" },
        { "MinecraftWinHeight", "480" },
        { "MinMemAlloc", "512" },
        { "MaxMemAlloc", std::to_string(platform::defaultMaxJvmMemMiB()) },
        { "PermGen", "128" },
        { "AutomaticJavaSwitch", "true" },
        { "AutomaticJavaDownload", "true" },
        { "IgnoreJavaCompatibility", "false" },
        { "LogPrePostOutput", "true" },
        { "ModDependenciesDisabled", "false" },
    };
    const auto it = s_defaults.find(key);
    return it == s_defaults.end() ? std::string() : it->second;
}

Config& globalConfig()
{
    static Config s_config;
    return s_config;
}

Status loadGlobalConfig()
{
    globalConfig().setFile(paths::config());
    return globalConfig().load();
}

}  // namespace core
