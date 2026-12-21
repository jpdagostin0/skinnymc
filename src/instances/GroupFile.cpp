// SPDX-License-Identifier: GPL-3.0-only
#include "instances/GroupFile.h"

#include <system_error>
#include <vector>

#include "core/Json.h"

namespace instances {

core::Status GroupFile::load(const std::filesystem::path& file, const std::filesystem::path& legacyFile)
{
    m_file = file;
    m_groupOf.clear();
    m_groupData.clear();
    m_ungroupedHidden = false;

    std::error_code error;
    auto source = file;
    if (!std::filesystem::exists(source, error)) {
        if (!std::filesystem::exists(legacyFile, error)) {
            return {};
        }
        source = legacyFile;
    }
    auto root = core::readJson(source);
    if (!root) {
        return core::fail(root.error());
    }
    if (!root->is_object()) {
        return core::fail(source.string() + " isn't a valid instance group file.");
    }
    // Prism writes the version as the string "1" but compares it as a number.
    const auto& version = (*root)["formatVersion"];
    const bool versionOk = (version.is_string() && version.get<std::string>() == "1") ||
                           (version.is_number_integer() && version.get<int>() == 1);
    if (!versionOk || !(*root)["groups"].is_object()) {
        return {};
    }
    for (const auto& [name, groupObj] : (*root)["groups"].items()) {
        if (name.empty() || !groupObj.is_object() || !groupObj.contains("instances") ||
            !groupObj["instances"].is_array()) {
            continue;
        }
        m_groupData[name] = { core::value<bool>(groupObj, "hidden", false), core::value<std::string>(groupObj, "icon") };
        for (const auto& id : groupObj["instances"]) {
            if (id.is_string()) {
                m_groupOf[id.get<std::string>()] = name;
            }
        }
    }
    if (const auto it = root->find("ungrouped"); it != root->end()) {
        m_ungroupedHidden = core::value<bool>(*it, "hidden", false);
    }
    return {};
}

core::Status GroupFile::save() const
{
    std::map<std::string, std::vector<std::string>> members;
    for (const auto& [id, group] : m_groupOf) {
        members[group].push_back(id);
    }
    core::Json groups = core::Json::object();
    for (const auto& [name, ids] : members) {
        const auto data = m_groupData.find(name);
        groups[name] = {
            { "hidden", data != m_groupData.end() && data->second.hidden },
            { "icon", data != m_groupData.end() ? data->second.icon : std::string() },
            { "instances", ids },
        };
    }
    core::Json root = { { "formatVersion", "1" }, { "groups", groups } };
    if (m_ungroupedHidden) {
        root["ungrouped"] = { { "hidden", true } };
    }
    return core::writeJson(m_file, root);
}

std::string GroupFile::group(const std::string& id) const
{
    const auto it = m_groupOf.find(id);
    return it == m_groupOf.end() ? std::string() : it->second;
}

void GroupFile::setGroup(const std::string& id, const std::string& group)
{
    if (group.empty()) {
        m_groupOf.erase(id);
    } else {
        m_groupOf[id] = group;
    }
}

}  // namespace instances
