// SPDX-License-Identifier: GPL-3.0-only
#include "content/CurseForge.h"

#include <algorithm>

#include "core/BuildInfo.h"
#include "core/Config.h"
#include "core/Fs.h"
#include "net/Http.h"

namespace content::curseforge {

namespace {

constexpr const char* s_api = "https://api.curseforge.com/v1";
constexpr int s_minecraft = 432;

core::Result<std::vector<std::string>> headers()
{
    const auto key = apiKey();
    if (key.empty()) {
        return core::fail("CurseForge needs an API key; set one in the settings (FlameKeyOverride).");
    }
    return std::vector<std::string>{ "x-api-key: " + key, "Accept: application/json" };
}

core::Result<core::Json> get(const std::string& url, core::Job& job)
{
    auto header = headers();
    if (!header) {
        return core::fail(header.error());
    }
    return net::getJson(url, *header, &job);
}

core::Result<core::Json> post(const std::string& url, const core::Json& body, core::Job& job)
{
    auto header = headers();
    if (!header) {
        return core::fail(header.error());
    }
    return net::postJson(url, body, *header, &job);
}

int classId(Kind kind)
{
    switch (kind) {
        case Kind::ResourcePack: return 12;
        case Kind::ShaderPack: return 6552;
        case Kind::Modpack: return 4471;
        default: return 6;
    }
}

/// https://docs.curseforge.com/rest-api/#tocS_ModLoaderType; 0 for loaders CurseForge can't filter by.
int loaderType(const std::string& loader)
{
    if (loader == "forge") {
        return 1;
    }
    if (loader == "fabric") {
        return 4;
    }
    if (loader == "quilt") {
        return 5;
    }
    if (loader == "neoforge") {
        return 6;
    }
    return 0;
}

std::string str(const core::Json& object, const char* key)
{
    return core::value<std::string>(object, key);
}

std::string idText(const core::Json& object, const char* key)
{
    const auto value = core::value<std::int64_t>(object, key, 0);
    return value == 0 ? std::string() : std::to_string(value);
}

std::string lower(std::string text)
{
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

Project parseProject(const core::Json& object)
{
    Project project;
    project.provider = Provider::CurseForge;
    project.id = idText(object, "id");
    project.slug = str(object, "slug");
    project.name = str(object, "name");
    project.summary = str(object, "summary");
    const auto authors = core::value<core::Json>(object, "authors");
    if (authors.is_array() && !authors.empty()) {
        project.author = str(authors[0], "name");
    }
    const auto logo = core::value<core::Json>(object, "logo");
    project.iconUrl = str(logo, "thumbnailUrl");
    if (project.iconUrl.empty()) {
        project.iconUrl = str(logo, "url");
    }
    project.downloads = core::value<std::int64_t>(object, "downloadCount", 0);
    return project;
}

std::string relationType(int relation)
{
    switch (relation) {
        case 1: return "EMBEDDED";
        case 2: return "OPTIONAL";
        case 3: return "REQUIRED";
        case 4: return "TOOL";
        case 5: return "INCOMPATIBLE";
        case 6: return "INCLUDE";
        default: return "UNKNOWN";
    }
}

/// Prism's FlameMod::loadIndexedPackVersion.
remote::File parseFile(const core::Json& object)
{
    remote::File file;
    auto& version = file.version;
    version.provider = Provider::CurseForge;
    version.id = idText(object, "id");
    version.projectId = idText(object, "modId");
    version.name = str(object, "displayName");
    version.versionNumber = version.name;  // CurseForge files have a display name only
    version.fileName = core::fs::sanitizeName(str(object, "fileName"));
    version.url = str(object, "downloadUrl");
    version.size = core::value<std::int64_t>(object, "fileLength", 0);
    version.date = str(object, "fileDate");
    switch (core::value<int>(object, "releaseType", 0)) {
        case 1: version.releaseType = "release"; break;
        case 2: version.releaseType = "beta"; break;
        case 3: version.releaseType = "alpha"; break;
        default: break;
    }
    bool client = false;
    bool server = false;
    for (const auto& tag : core::value<core::Json>(object, "gameVersions")) {
        if (!tag.is_string()) {
            continue;
        }
        const auto text = tag.get<std::string>();
        if (text.find('.') != std::string::npos) {
            version.minecraftVersions.push_back(text);
        } else if (text == "Client") {
            client = true;
        } else if (text == "Server") {
            server = true;
        } else if (loaderType(lower(text)) != 0 || lower(text) == "liteloader") {
            version.loaders.push_back(lower(text));
        }
    }
    file.side = client && server ? "both" : client ? "client" : server ? "server" : "";
    // algo 1 = sha1, 2 = md5; Prism keeps the first one it knows
    for (const auto& hash : core::value<core::Json>(object, "hashes")) {
        const int algo = core::value<int>(hash, "algo", 1);
        if (algo == 1 && version.sha1.empty()) {
            version.sha1 = str(hash, "value");
        }
        if (file.hash.empty() && (algo == 1 || algo == 2)) {
            file.hashFormat = algo == 1 ? "sha1" : "md5";
            file.hash = str(hash, "value");
        }
    }
    for (const auto& dependency : core::value<core::Json>(object, "dependencies")) {
        const auto type = relationType(core::value<int>(dependency, "relationType", 0));
        const auto projectId = idText(dependency, "modId");
        file.dependencies.push_back({ .addonId = projectId, .type = type, .version = "" });
        if (type == "REQUIRED" || type == "OPTIONAL") {
            version.dependencies.push_back({ .projectId = projectId, .versionId = "", .required = type == "REQUIRED" });
        }
    }
    return file;
}

bool fits(const remote::File& file, Kind kind, const std::string& minecraftVersion, const std::vector<std::string>& loaders)
{
    const auto& version = file.version;
    if (!minecraftVersion.empty() && std::ranges::find(version.minecraftVersions, minecraftVersion) == version.minecraftVersions.end()) {
        return false;
    }
    const auto filter = remote::loaderFilter(kind, loaders);
    if (filter.empty() || version.loaders.empty()) {
        return true;
    }
    return std::ranges::any_of(filter, [&version](const std::string& loader) {
        return std::ranges::find(version.loaders, loader) != version.loaders.end();
    });
}

}  // namespace

std::string apiKey()
{
    if (auto key = core::globalConfig().getString("FlameKeyOverride"); !key.empty()) {
        return key;
    }
    return core::build::curseForgeApiKey;
}

std::string websiteUrl(Kind kind, const std::string& slug)
{
    const char* section = "mc-mods";
    switch (kind) {
        case Kind::ResourcePack: section = "texture-packs"; break;
        case Kind::ShaderPack: section = "shaders"; break;
        case Kind::Modpack: section = "modpacks"; break;
        default: break;
    }
    return std::string("https://www.curseforge.com/minecraft/") + section + "/" + slug;
}

core::Result<std::vector<Project>> search(const SearchQuery& query, core::Job& job)
{
    std::string url = std::string(s_api) + "/mods/search?gameId=" + std::to_string(s_minecraft) + "&classId=" + std::to_string(classId(query.kind)) +
                      "&index=" + std::to_string(query.offset) + "&pageSize=" + std::to_string(std::min(query.limit, 50));
    if (!query.text.empty()) {
        url += "&searchFilter=" + net::urlEncode(query.text);
    }
    // Popularity: without it CurseForge's text search puts poor matches first
    url += "&sortField=2&sortOrder=desc";
    std::vector<std::string> types;
    for (const auto& loader : remote::loaderFilter(query.kind, query.loaders)) {
        if (const int type = loaderType(loader); type != 0) {
            types.push_back(std::to_string(type));
        }
    }
    if (!types.empty()) {
        std::string list = "[";
        for (const auto& type : types) {
            list += (list.size() > 1 ? "," : "") + type;
        }
        url += "&modLoaderTypes=" + net::urlEncode(list + "]");
    }
    if (!query.minecraftVersion.empty()) {
        url += "&gameVersion=" + net::urlEncode(query.minecraftVersion);
    }
    const auto response = get(url, job);
    if (!response) {
        return core::fail("Couldn't search CurseForge: " + response.error());
    }
    std::vector<Project> projects;
    for (const auto& object : core::value<core::Json>(*response, "data")) {
        projects.push_back(parseProject(object));
    }
    return projects;
}

core::Result<remote::ProjectInfo> project(const std::string& id, core::Job& job)
{
    const auto response = get(std::string(s_api) + "/mods/" + net::urlEncode(id), job);
    if (!response) {
        return core::fail("Couldn't load the CurseForge project " + id + ": " + response.error());
    }
    const auto data = core::value<core::Json>(*response, "data");
    remote::ProjectInfo info;
    info.project = parseProject(data);
    info.websiteUrl = str(core::value<core::Json>(data, "links"), "websiteUrl");
    return info;
}

core::Result<std::vector<remote::File>> versions(const std::string& projectId, Kind kind, const std::string& minecraftVersion,
                                                 const std::vector<std::string>& loaders, core::Job& job)
{
    // the loader is filtered here rather than by the API: a Quilt instance takes Quilt and Fabric files
    std::string url = std::string(s_api) + "/mods/" + net::urlEncode(projectId) + "/files?pageSize=10000";
    if (!minecraftVersion.empty()) {
        url += "&gameVersion=" + net::urlEncode(minecraftVersion);
    }
    const auto response = get(url, job);
    if (!response) {
        return core::fail("Couldn't load the files of " + projectId + " from CurseForge: " + response.error());
    }
    std::vector<remote::File> files;
    for (const auto& object : core::value<core::Json>(*response, "data")) {
        auto file = parseFile(object);
        if (!file.version.id.empty() && fits(file, kind, minecraftVersion, loaders)) {
            files.push_back(std::move(file));
        }
    }
    remote::sortNewestFirst(files);
    return files;
}

core::Result<std::vector<remote::File>> filesById(const std::vector<std::string>& fileIds, core::Job& job)
{
    if (fileIds.empty()) {
        return std::vector<remote::File>{};
    }
    core::Json ids = core::Json::array();
    for (const auto& id : fileIds) {
        try {
            ids.push_back(std::stoll(id));
        } catch (const std::exception&) {
            return core::fail("\"" + id + "\" isn't a CurseForge file id.");
        }
    }
    const auto response = post(std::string(s_api) + "/mods/files", core::Json{ { "fileIds", ids } }, job);
    if (!response) {
        return core::fail("Couldn't load files from CurseForge: " + response.error());
    }
    std::vector<remote::File> unordered;
    for (const auto& object : core::value<core::Json>(*response, "data")) {
        unordered.push_back(parseFile(object));
    }
    std::vector<remote::File> files;
    for (const auto& id : fileIds) {
        const auto it = std::ranges::find_if(unordered, [&id](const remote::File& f) { return f.version.id == id; });
        if (it != unordered.end()) {
            files.push_back(*it);
        }
    }
    return files;
}

}  // namespace content::curseforge
