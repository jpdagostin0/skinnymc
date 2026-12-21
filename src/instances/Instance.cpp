// SPDX-License-Identifier: GPL-3.0-only
#include "instances/Instance.h"

#include <charconv>
#include <optional>
#include <system_error>

#include "instances/SettingKeys.h"
#include "instances/Uuid.h"

namespace instances {

namespace {

/// The value stored under \a key or one of its older names, if any.
std::optional<std::string> stored(const core::Config& config, const std::string& key)
{
    if (config.has(key)) {
        return config.getString(key);
    }
    for (const auto& synonym : settings::synonyms(key)) {
        if (config.has(synonym)) {
            return config.getString(synonym);
        }
    }
    return std::nullopt;
}

std::string globalSetting(const std::string& key)
{
    if (auto value = stored(core::globalConfig(), key)) {
        return *value;
    }
    return settings::globalDefault(key);
}

bool isTrue(const std::string& value)
{
    return value == "true" || value == "1";
}

std::int64_t toInt64(const std::string& text)
{
    std::int64_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

/// Removes \a key and its older names from the instance (Prism's INISettingsObject::resetSetting).
void resetKey(core::Config& config, const std::string& key)
{
    if (config.has(key)) {
        config.reset(key);
    }
    for (const auto& synonym : settings::synonyms(key)) {
        if (config.has(synonym)) {
            config.reset(synonym);
        }
    }
}

}  // namespace

Instance::Instance(std::filesystem::path dir)
    : m_dir(std::move(dir)), m_id(m_dir.filename().string()), m_config(m_dir / "instance.cfg")
{}

core::Result<std::shared_ptr<Instance>> Instance::load(const std::filesystem::path& dir)
{
    std::error_code error;
    if (!std::filesystem::is_regular_file(dir / "instance.cfg", error)) {
        return core::fail(dir.string() + " isn't an instance: it has no instance.cfg.");
    }
    auto instance = std::shared_ptr<Instance>(new Instance(dir));
    SKINNY_TRY(instance->m_config.load());
    const auto type = instance->m_config.getString("InstanceType");
    if (!type.empty() && type != "OneSix") {
        return core::fail("The instance in " + dir.string() + " has the unsupported type \"" + type + "\".");
    }
    // Prism gives every instance a uuid the first time it loads it.
    if (instance->m_config.getString("uuid").empty()) {
        instance->m_config.set("uuid", randomUuid());
    }
    return instance;
}

std::filesystem::path Instance::gameDir() const
{
    std::error_code error;
    const auto minecraft = m_dir / "minecraft";
    const auto dotMinecraft = m_dir / ".minecraft";
    if (std::filesystem::exists(dotMinecraft, error) && !std::filesystem::exists(minecraft, error)) {
        return dotMinecraft;
    }
    return minecraft;
}

std::string Instance::name() const
{
    if (auto value = stored(m_config, "name")) {
        return *value;
    }
    return *settings::instanceDefault("name");
}

core::Status Instance::setName(const std::string& name)
{
    const auto first = name.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return core::fail("An instance needs a name.");
    }
    const auto last = name.find_last_not_of(" \t\r\n");
    m_config.set("name", name.substr(first, last - first + 1));
    return {};
}

std::string Instance::setting(const std::string& key) const
{
    if (settings::globalOnly(key)) {
        return globalSetting(key);
    }
    if (const auto gate = settings::gateOf(key); !gate.empty()) {
        if (isTrue(stored(m_config, gate).value_or("false"))) {
            if (auto value = stored(m_config, key)) {
                return *value;
            }
        }
        return globalSetting(key);
    }
    if (auto value = stored(m_config, key)) {
        return *value;
    }
    if (auto value = settings::instanceDefault(key)) {
        return *value;
    }
    return globalSetting(key);
}

void Instance::setOverride(const std::string& key, std::string value)
{
    // Prism's gateless passthroughs write through to the global settings.
    if (settings::globalOnly(key)) {
        core::globalConfig().set(key, std::move(value));
        return;
    }
    if (const auto gate = settings::gateOf(key); !gate.empty()) {
        m_config.set(gate, "true");
    }
    for (const auto& synonym : settings::synonyms(key)) {
        if (m_config.has(synonym)) {
            m_config.reset(synonym);
        }
    }
    m_config.set(key, std::move(value));
}

void Instance::clearOverride(const std::string& group)
{
    const auto gate = group.starts_with("Override") ? group : "Override" + group;
    const auto keys = settings::groupKeys(gate);
    if (keys.empty()) {
        return;
    }
    m_config.set(gate, "false");
    for (const auto& key : keys) {
        resetKey(m_config, key);
    }
}

std::int64_t Instance::lastLaunch() const
{
    return toInt64(m_config.getString("lastLaunchTime"));
}

void Instance::recordLaunch(std::int64_t startMs, std::int64_t playedSeconds)
{
    const auto total = toInt64(m_config.getString("totalTimePlayed")) + playedSeconds;
    m_config.set("lastLaunchTime", std::to_string(startMs));
    m_config.set("lastTimePlayed", std::to_string(playedSeconds));
    m_config.set("totalTimePlayed", std::to_string(total));
}

}  // namespace instances
