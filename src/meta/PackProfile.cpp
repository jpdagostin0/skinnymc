// SPDX-License-Identifier: GPL-3.0-only
#include "meta/PackProfile.h"

#include <algorithm>

#include "core/Paths.h"
#include "meta/ComponentFile.h"
#include "meta/MetaJson.h"
#include "meta/VersionFile.h"

namespace meta {

namespace {

constexpr const char* packFileName = "mmc-pack.json";

// members of a component this program reads and writes itself; everything else goes to Component::extra
constexpr const char* knownMembers[] = { "uid", "version", "cachedName", "cachedVersion", "cachedRequires",
                                         "important", "dependencyOnly", "disabled" };

core::Result<Component> componentFromJson(const core::Json& object)
{
    Component out;
    out.uid = core::value<std::string>(object, "uid");
    if (out.uid.empty()) {
        return core::fail("mmc-pack.json contains a component without a uid.");
    }
    out.version = core::value<std::string>(object, "version");
    out.cachedName = core::value<std::string>(object, "cachedName");
    out.cachedVersion = core::value<std::string>(object, "cachedVersion");
    out.cachedRequires = parseRequires(object, "cachedRequires");
    out.important = core::value<bool>(object, "important");
    out.dependencyOnly = core::value<bool>(object, "dependencyOnly");
    out.disabled = core::value<bool>(object, "disabled");
    for (const auto& [key, value] : object.items()) {
        if (!std::ranges::contains(knownMembers, key)) {
            out.extra[key] = value;
        }
    }
    return out;
}

core::Json componentToJson(const Component& component)
{
    core::Json out = component.extra.is_object() ? component.extra : core::Json::object();
    out["uid"] = component.uid;
    auto setString = [&](const char* key, const std::string& value) {
        if (value.empty()) {
            out.erase(key);
        } else {
            out[key] = value;
        }
    };
    auto setFlag = [&](const char* key, bool value) {
        if (value) {
            out[key] = true;
        } else {
            out.erase(key);
        }
    };
    setString("version", component.version);
    setString("cachedName", component.cachedName);
    setString("cachedVersion", component.cachedVersion);
    if (component.cachedRequires.empty()) {
        out.erase("cachedRequires");
    } else {
        out["cachedRequires"] = serializeRequires(component.cachedRequires);
    }
    setFlag("important", component.important);
    setFlag("dependencyOnly", component.dependencyOnly);
    setFlag("disabled", component.disabled);
    return out;
}

}  // namespace

core::Result<PackProfile> PackProfile::load(const std::filesystem::path& instanceDir)
{
    PackProfile profile;
    profile.m_dir = instanceDir;
    const auto file = instanceDir / packFileName;
    std::error_code error;
    if (!std::filesystem::exists(file, error)) {
        return profile;
    }
    auto json = core::readJson(file);
    if (!json) {
        return core::fail(json.error());
    }
    if (!json->is_object()) {
        return core::fail("The component list (mmc-pack.json) of this instance is broken.");
    }
    if (core::value<int>(*json, "formatVersion", 0) != 1) {
        return core::fail("The component list (mmc-pack.json) of this instance has an unsupported format version.");
    }
    if (const auto components = json->find("components"); components != json->end() && components->is_array()) {
        for (const auto& entry : *components) {
            auto component = componentFromJson(entry);
            if (!component) {
                return core::fail(component.error());
            }
            profile.m_components.push_back(std::move(*component));
        }
    }
    for (const auto& [key, value] : json->items()) {
        if (key != "components" && key != "formatVersion") {
            profile.m_extra[key] = value;
        }
    }
    return profile;
}

core::Status PackProfile::save() const
{
    core::Json out = m_extra.is_object() ? m_extra : core::Json::object();
    auto components = core::Json::array();
    for (const auto& component : m_components) {
        components.push_back(componentToJson(component));
    }
    out["components"] = std::move(components);
    out["formatVersion"] = 1;
    if (auto written = core::writeJson(m_dir / packFileName, out); !written) {
        return core::fail("Couldn't save the component list of the instance: " + written.error());
    }
    return {};
}

std::string PackProfile::version(const std::string& uid) const
{
    for (const auto& component : m_components) {
        if (component.uid == uid) {
            return component.version;
        }
    }
    return {};
}

std::vector<std::string> PackProfile::loaders() const
{
    std::vector<std::string> out;
    for (const auto& loader : meta::loaders()) {
        const bool present = std::ranges::any_of(m_components, [&](const Component& c) { return c.uid == loader.uid && !c.disabled; });
        if (!present) {
            continue;
        }
        out.push_back(loader.platformName);
        if (loader.platformName == "quilt" && !std::ranges::contains(out, std::string("fabric"))) {
            out.push_back("fabric");
        }
    }
    return out;
}

void PackProfile::setComponent(const std::string& uid, const std::string& version)
{
    // Prism's creation sets Minecraft as important (it can't be removed and drives the other versions)
    const bool important = uid == "net.minecraft";
    const auto it = std::ranges::find(m_components, uid, &Component::uid);
    if (it != m_components.end()) {
        it->version = version;
        if (!version.empty()) {
            it->dependencyOnly = false;
            it->important = important;
        }
        return;
    }
    Component component;
    component.uid = uid;
    component.version = version;
    component.important = important;
    component.cachedName = displayName(uid);
    if (uid == "net.minecraft") {
        m_components.insert(m_components.begin(), std::move(component));
    } else {
        m_components.push_back(std::move(component));
    }
}

void PackProfile::removeComponent(const std::string& uid)
{
    std::erase_if(m_components, [&](const Component& component) { return component.uid == uid; });
}

core::Result<LaunchProfile> PackProfile::launchProfile(core::Job& job) const
{
    const auto context = RuntimeContext::current();
    LaunchProfile profile;
    for (const auto& component : m_components) {
        if (component.disabled) {
            continue;
        }
        auto loaded = loadComponentFile(m_dir, component.uid, component.version, job);
        if (!loaded) {
            return core::fail(loaded.error());
        }
        if (!loaded->file.problems.empty()) {
            return core::fail(loaded->file.problems.front());
        }
        applyVersionFile(loaded->file, profile, context, m_dir);
    }
    if (profile.mainClass.empty()) {
        return core::fail("The instance's components don't name a main class; is Minecraft missing?");
    }
    if (profile.assets.id.empty()) {
        profile.assets.id = "legacy";
    }
    return profile;
}

}  // namespace meta
