// SPDX-License-Identifier: GPL-3.0-only
#include <cstdlib>

#include "content/import/Planners.h"
#include "core/BuildInfo.h"
#include "core/Config.h"
#include "core/Hash.h"
#include "net/Http.h"

namespace content::imports {

namespace {

std::string apiKey()
{
    auto key = core::globalConfig().getString("FlameKeyOverride");
    return key.empty() ? std::string(core::build::curseForgeApiKey) : key;
}

/// Class and website of each project: POST /v1/mods. Platforms.h's Project has neither, so ask directly.
core::Result<std::map<std::string, CurseProject>> curseProjects(const std::vector<std::string>& ids, core::Job& job)
{
    core::Json body = { { "modIds", core::Json::array() }, { "filterPcOnly", true } };
    for (const auto& id : ids) {
        try {
            body["modIds"].push_back(std::stoll(id));
        } catch (const std::exception&) {
            return core::fail("The CurseForge project id \"" + id + "\" isn't a number.");
        }
    }
    auto response = net::postJson("https://api.curseforge.com/v1/mods", body, { "x-api-key: " + apiKey(), "Accept: application/json" }, &job);
    if (!response) {
        return core::fail("Couldn't look up the modpack's projects on CurseForge: " + response.error());
    }
    std::map<std::string, CurseProject> projects;
    if (const auto data = response->find("data"); data != response->end() && data->is_array()) {
        for (const auto& entry : *data) {
            const auto id = core::value<std::int64_t>(entry, "id", 0);
            if (id == 0) {
                continue;
            }
            CurseProject project;
            project.classId = core::value<int>(entry, "classId", 0);
            if (const auto links = entry.find("links"); links != entry.end()) {
                project.websiteUrl = core::value<std::string>(*links, "websiteUrl");
            }
            projects.emplace(std::to_string(id), std::move(project));
        }
    }
    return projects;
}

}  // namespace

core::Status resolveCurseForge(Plan& plan, core::Job& job)
{
    if (plan.curseFiles.empty()) {
        return {};
    }
    if (apiKey().empty()) {
        return core::fail("This modpack needs files from CurseForge, but this build has no CurseForge API key (set FlameKeyOverride).");
    }
    job.step("import", "Resolving " + std::to_string(plan.curseFiles.size()) + " CurseForge files");
    std::vector<std::pair<std::string, std::string>> ids;
    std::vector<std::string> projectIds;
    for (const auto& ref : plan.curseFiles) {
        ids.emplace_back(ref.projectId, ref.fileId);
        if (ref.folder.empty() && std::ranges::find(projectIds, ref.projectId) == projectIds.end()) {
            projectIds.push_back(ref.projectId);
        }
    }
    auto files = content::files(Provider::CurseForge, ids, job);
    if (!files) {
        return core::fail("Couldn't look up the modpack's files on CurseForge: " + files.error());
    }
    std::map<std::string, CurseProject> projects;
    if (!projectIds.empty()) {
        auto found = curseProjects(projectIds, job);
        if (!found) {
            return core::fail(std::move(found).error());
        }
        projects = std::move(*found);
    }
    return resolveCurseFiles(plan, *files, projects);
}

std::vector<std::filesystem::path> downloadDirs()
{
    std::vector<std::filesystem::path> dirs;
    if (auto setting = core::globalConfig().getString("DownloadsDir"); !setting.empty()) {
        dirs.emplace_back(setting);
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        dirs.push_back(std::filesystem::path(home) / "Downloads");
    }
    return dirs;
}

core::Status locateBlockedFiles(Plan& plan, const std::vector<std::filesystem::path>& dirs)
{
    std::string missing;
    for (auto& file : plan.files) {
        if (!file.urls.empty()) {
            continue;
        }
        const auto name = std::filesystem::path(file.path).filename();
        for (const auto& dir : dirs) {
            const auto candidate = dir / name;
            std::error_code error;
            if (!std::filesystem::is_regular_file(candidate, error)) {
                continue;
            }
            if (!file.sha1.empty()) {
                const auto digest = core::hash::fileDigest(core::hash::Algorithm::Sha1, candidate);
                if (!digest || *digest != file.sha1) {
                    continue;
                }
            }
            file.localSource = candidate;
            break;
        }
        if (file.localSource.empty()) {
            missing += "\n  " + name.string() + "\n    " + file.websiteUrl;
        }
    }
    if (!missing.empty()) {
        const auto where = dirs.empty() ? std::string("your downloads folder") : dirs.back().string();
        return core::fail("These files are not available for download in third party launchers. Download them into " + where +
                          " and import again:" + missing);
    }
    return {};
}

}  // namespace content::imports
