// SPDX-License-Identifier: GPL-3.0-only
#include "content/Platforms.h"

#include "content/CurseForge.h"
#include "content/Modrinth.h"

namespace content {

namespace {

std::vector<FileVersion> publicVersions(std::vector<remote::File> files)
{
    std::vector<FileVersion> versions;
    versions.reserve(files.size());
    for (auto& file : files) {
        versions.push_back(std::move(file.version));
    }
    return versions;
}

}  // namespace

std::string providerName(Provider provider)
{
    return provider == Provider::Modrinth ? "Modrinth" : "CurseForge";
}

bool curseForgeAvailable()
{
    return !curseforge::apiKey().empty();
}

core::Result<std::vector<Project>> search(const SearchQuery& query, core::Job& job)
{
    return query.provider == Provider::Modrinth ? modrinth::search(query, job) : curseforge::search(query, job);
}

core::Result<Project> project(Provider provider, const std::string& id, core::Job& job)
{
    auto info = provider == Provider::Modrinth ? modrinth::project(id, job) : curseforge::project(id, job);
    if (!info) {
        return core::fail(info.error());
    }
    return std::move(info->project);
}

core::Result<std::vector<FileVersion>> versions(Provider provider, const std::string& projectId, Kind kind, const std::string& minecraftVersion,
                                                const std::vector<std::string>& loaders, core::Job& job)
{
    auto files = provider == Provider::Modrinth ? modrinth::versions(projectId, kind, minecraftVersion, loaders, job)
                                                : curseforge::versions(projectId, kind, minecraftVersion, loaders, job);
    if (!files) {
        return core::fail(files.error());
    }
    return publicVersions(std::move(*files));
}

core::Result<std::vector<FileVersion>> files(Provider provider, const std::vector<std::pair<std::string, std::string>>& projectAndFileIds,
                                             core::Job& job)
{
    std::vector<std::string> ids;
    ids.reserve(projectAndFileIds.size());
    for (const auto& [projectId, fileId] : projectAndFileIds) {
        ids.push_back(fileId);
    }
    auto found = provider == Provider::Modrinth ? modrinth::versionsById(ids, job) : curseforge::filesById(ids, job);
    if (!found) {
        return core::fail(found.error());
    }
    return publicVersions(std::move(*found));
}

}  // namespace content
