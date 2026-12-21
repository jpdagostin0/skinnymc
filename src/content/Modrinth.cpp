// SPDX-License-Identifier: GPL-3.0-only
#include "content/Modrinth.h"

#include <algorithm>

#include "core/Config.h"
#include "core/Fs.h"
#include "net/Http.h"

namespace content::modrinth {

namespace {

constexpr const char* s_api = "https://api.modrinth.com/v2";

std::vector<std::string> headers()
{
    if (auto token = core::globalConfig().getString("ModrinthToken"); !token.empty()) {
        return { "Authorization: " + token };
    }
    return {};
}

core::Result<core::Json> get(const std::string& url, core::Job& job)
{
    return net::getJson(url, headers(), &job);
}

std::string projectType(Kind kind)
{
    switch (kind) {
        case Kind::ResourcePack: return "resourcepack";
        case Kind::ShaderPack: return "shader";
        case Kind::Modpack: return "modpack";
        default: return "mod";
    }
}

/// ["a","b"] as JSON text, for Modrinth's list parameters.
std::string jsonList(const std::vector<std::string>& items)
{
    return core::Json(items).dump();
}

std::string str(const core::Json& object, const char* key)
{
    return core::value<std::string>(object, key);
}

std::string sideOf(const core::Json& project)
{
    const auto wanted = [](const std::string& side) { return side == "required" || side == "optional"; };
    const bool client = wanted(str(project, "client_side"));
    const bool server = wanted(str(project, "server_side"));
    return client && server ? "both" : server ? "server" : client ? "client" : "";
}

std::string dependencyType(const std::string& type)
{
    if (type == "required" || type == "optional" || type == "incompatible" || type == "embedded") {
        std::string upper = type;
        std::ranges::transform(upper, upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return upper;
    }
    return "UNKNOWN";
}

Project parseProject(const core::Json& object)
{
    Project project;
    project.provider = Provider::Modrinth;
    project.id = str(object, "project_id");
    if (project.id.empty()) {
        project.id = str(object, "id");
    }
    project.slug = str(object, "slug");
    project.name = str(object, "title");
    project.summary = str(object, "description");
    project.author = str(object, "author");
    project.iconUrl = str(object, "icon_url");
    project.downloads = core::value<std::int64_t>(object, "downloads");
    return project;
}

/// Prism's Modrinth::loadIndexedPackVersion: the primary file (else the last one), sha512 preferred.
std::optional<remote::File> parseVersion(const core::Json& object)
{
    const auto files = core::value<core::Json>(object, "files");
    const auto gameVersions = core::value<core::Json>(object, "game_versions");
    if (!files.is_array() || files.empty() || !gameVersions.is_array() || gameVersions.empty()) {
        return std::nullopt;
    }
    remote::File file;
    auto& version = file.version;
    version.provider = Provider::Modrinth;
    version.id = str(object, "id");
    version.projectId = str(object, "project_id");
    version.name = str(object, "name");
    version.versionNumber = str(object, "version_number");
    version.releaseType = str(object, "version_type");
    version.date = str(object, "date_published");
    for (const auto& gameVersion : gameVersions) {
        if (gameVersion.is_string()) {
            const auto text = gameVersion.get<std::string>();
            // both spellings, so filtering by Prism's "1.20 Pre-Release 1" and Modrinth's "1.20-pre1" works
            for (auto name : { fromModrinthVersion(text), text }) {
                if (std::ranges::find(version.minecraftVersions, name) == version.minecraftVersions.end()) {
                    version.minecraftVersions.push_back(std::move(name));
                }
            }
        }
    }
    for (const auto& loader : core::value<core::Json>(object, "loaders")) {
        if (loader.is_string()) {
            version.loaders.push_back(loader.get<std::string>());
        }
    }
    for (const auto& dependency : core::value<core::Json>(object, "dependencies")) {
        const auto type = dependencyType(str(dependency, "dependency_type"));
        file.dependencies.push_back({ .addonId = str(dependency, "project_id"), .type = type, .version = str(dependency, "version_id") });
        if (type == "REQUIRED" || type == "OPTIONAL") {
            version.dependencies.push_back(
                { .projectId = str(dependency, "project_id"), .versionId = str(dependency, "version_id"), .required = type == "REQUIRED" });
        }
    }

    std::size_t chosen = files.size() - 1;
    for (std::size_t i = 0; i + 1 < files.size(); ++i) {
        if (core::value<bool>(files[i], "primary", false)) {
            chosen = i;
            break;
        }
    }
    const auto& primary = files[chosen];
    version.url = str(primary, "url");
    version.fileName = core::fs::sanitizeName(str(primary, "filename"));
    version.size = core::value<std::int64_t>(primary, "size", 0);
    const auto hashes = core::value<core::Json>(primary, "hashes");
    version.sha1 = str(hashes, "sha1");
    version.sha512 = str(hashes, "sha512");
    file.hashFormat = version.sha512.empty() ? "sha1" : "sha512";
    file.hash = version.sha512.empty() ? version.sha1 : version.sha512;
    if (version.url.empty()) {
        return std::nullopt;
    }
    return file;
}

std::vector<remote::File> parseVersions(const core::Json& array)
{
    std::vector<remote::File> files;
    if (array.is_array()) {
        for (const auto& object : array) {
            if (auto file = parseVersion(object)) {
                files.push_back(std::move(*file));
            }
        }
    }
    return files;
}

}  // namespace

std::string toModrinthVersion(std::string version)
{
    static constexpr std::string_view s_pre = " Pre-Release ";
    if (const auto at = version.find(s_pre); at != std::string::npos) {
        version.replace(at, s_pre.size(), "-pre");
    }
    std::ranges::replace(version, ' ', '-');
    return version;
}

std::string fromModrinthVersion(std::string version)
{
    if (const auto at = version.find("-pre"); at != std::string::npos) {
        version.replace(at, 4, " Pre-Release ");
        std::ranges::replace(version, '-', ' ');
        // the dash of "Pre-Release" itself was just replaced too
        if (const auto broken = version.find(" Pre Release "); broken != std::string::npos) {
            version.replace(broken, 13, " Pre-Release ");
        }
        return version;
    }
    std::ranges::replace(version, '-', ' ');
    return version;
}

core::Result<std::vector<Project>> search(const SearchQuery& query, core::Job& job)
{
    // facets: AND of OR-groups (https://docs.modrinth.com/api/operations/searchprojects/)
    core::Json facets = core::Json::array();
    if (const auto loaders = remote::loaderFilter(query.kind, query.loaders); !loaders.empty()) {
        core::Json group = core::Json::array();
        for (const auto& loader : loaders) {
            group.push_back("categories:" + loader);
        }
        facets.push_back(group);
    }
    if (!query.minecraftVersion.empty()) {
        facets.push_back(core::Json::array({ "versions:" + toModrinthVersion(query.minecraftVersion) }));
    }
    facets.push_back(core::Json::array({ "project_type:" + projectType(query.kind) }));

    std::string url = std::string(s_api) + "/search?offset=" + std::to_string(query.offset) + "&limit=" + std::to_string(query.limit);
    if (!query.text.empty()) {
        url += "&query=" + net::urlEncode(query.text);
    }
    url += "&facets=" + net::urlEncode(facets.dump());
    const auto response = get(url, job);
    if (!response) {
        return core::fail("Couldn't search Modrinth: " + response.error());
    }
    std::vector<Project> projects;
    for (const auto& hit : core::value<core::Json>(*response, "hits")) {
        projects.push_back(parseProject(hit));
    }
    return projects;
}

core::Result<remote::ProjectInfo> project(const std::string& id, core::Job& job)
{
    const auto response = get(std::string(s_api) + "/project/" + net::urlEncode(id), job);
    if (!response) {
        return core::fail("Couldn't load the Modrinth project " + id + ": " + response.error());
    }
    remote::ProjectInfo info;
    info.project = parseProject(*response);
    info.side = sideOf(*response);
    const auto type = str(*response, "project_type");
    info.websiteUrl = "https://modrinth.com/" + (type.empty() ? std::string("mod") : type) + "/" + info.project.slug;
    return info;
}

core::Result<std::vector<remote::File>> versions(const std::string& projectId, Kind kind, const std::string& minecraftVersion,
                                                 const std::vector<std::string>& loaders, core::Job& job)
{
    std::string url = std::string(s_api) + "/project/" + net::urlEncode(projectId) + "/version?include_changelog=false";
    if (!minecraftVersion.empty()) {
        url += "&game_versions=" + net::urlEncode(jsonList({ toModrinthVersion(minecraftVersion) }));
    }
    if (const auto filter = remote::loaderFilter(kind, loaders); !filter.empty()) {
        url += "&loaders=" + net::urlEncode(jsonList(filter));
    }
    const auto response = get(url, job);
    if (!response) {
        return core::fail("Couldn't load the versions of " + projectId + " from Modrinth: " + response.error());
    }
    auto files = parseVersions(*response);
    remote::sortNewestFirst(files);
    return files;
}

core::Result<std::vector<remote::File>> versionsById(const std::vector<std::string>& ids, core::Job& job)
{
    if (ids.empty()) {
        return std::vector<remote::File>{};
    }
    const auto response = get(std::string(s_api) + "/versions?ids=" + net::urlEncode(jsonList(ids)), job);
    if (!response) {
        return core::fail("Couldn't load versions from Modrinth: " + response.error());
    }
    auto unordered = parseVersions(*response);
    std::vector<remote::File> files;
    for (const auto& id : ids) {
        const auto it = std::ranges::find_if(unordered, [&id](const remote::File& f) { return f.version.id == id; });
        if (it != unordered.end()) {
            files.push_back(*it);
        }
    }
    return files;
}

}  // namespace content::modrinth
