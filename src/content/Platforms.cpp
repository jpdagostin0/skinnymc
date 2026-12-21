// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the content workstream
#include "content/Platforms.h"

namespace content {

std::string providerName(Provider provider) { return provider == Provider::Modrinth ? "Modrinth" : "CurseForge"; }
bool curseForgeAvailable() { return false; }
core::Result<std::vector<Project>> search(const SearchQuery&, core::Job&) { return core::fail("Not implemented yet."); }
core::Result<Project> project(Provider, const std::string&, core::Job&) { return core::fail("Not implemented yet."); }
core::Result<std::vector<FileVersion>> versions(Provider, const std::string&, Kind, const std::string&, const std::vector<std::string>&, core::Job&)
{
    return core::fail("Not implemented yet.");
}
core::Result<std::vector<FileVersion>> files(Provider, const std::vector<std::pair<std::string, std::string>>&, core::Job&)
{
    return core::fail("Not implemented yet.");
}
core::Status install(const instances::Instance&, const Project&, Kind, core::Job&, std::optional<FileVersion>) { return core::fail("Not implemented yet."); }

}  // namespace content
