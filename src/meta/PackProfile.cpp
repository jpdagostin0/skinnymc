// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the meta workstream
#include "meta/PackProfile.h"

namespace meta {

core::Result<PackProfile> PackProfile::load(const std::filesystem::path& instanceDir)
{
    PackProfile profile;
    profile.m_dir = instanceDir;
    return profile;
}
core::Status PackProfile::save() const { return core::fail("Not implemented yet."); }
std::string PackProfile::version(const std::string& uid) const
{
    for (const auto& component : m_components) {
        if (component.uid == uid) {
            return component.version;
        }
    }
    return {};
}
std::vector<std::string> PackProfile::loaders() const { return {}; }
void PackProfile::setComponent(const std::string&, const std::string&) {}
void PackProfile::removeComponent(const std::string&) {}
core::Status PackProfile::resolve(core::Job&) { return core::fail("Not implemented yet."); }
core::Result<LaunchProfile> PackProfile::launchProfile(core::Job&) const { return core::fail("Not implemented yet."); }

}  // namespace meta
