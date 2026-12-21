// SPDX-License-Identifier: GPL-3.0-only
#include <regex>

#include "content/import/Planners.h"
#include "core/Json.h"
#include "core/Log.h"
#include "meta/Meta.h"

namespace content::imports {

core::Result<Plan> planCurseForge(std::string_view manifestJson)
{
    auto parsed = core::parseJson(manifestJson, "manifest.json");
    if (!parsed) {
        return core::fail(std::move(parsed).error());
    }
    const auto& manifest = *parsed;
    const auto bad = [](const std::string& why) { return core::fail("Couldn't understand the CurseForge manifest: " + why); };
    if (core::value<std::string>(manifest, "manifestType") != "minecraftModpack") {
        return bad("it isn't a modpack manifest.");
    }
    if (const auto version = core::value<int>(manifest, "manifestVersion", -1); version != 1) {
        return bad("unknown manifest version " + std::to_string(version) + ".");
    }
    const auto minecraft = manifest.find("minecraft");
    if (minecraft == manifest.end() || !minecraft->is_object()) {
        return bad("\"minecraft\" is missing.");
    }

    Plan plan;
    plan.type = PackType::CurseForge;
    plan.name = core::value<std::string>(manifest, "name", "Unnamed");
    plan.version = core::value<std::string>(manifest, "version");
    plan.indexFolder = "flame";
    plan.indexName = "manifest.json";
    plan.indexText = std::string(manifestJson);

    auto mcVersion = core::value<std::string>(*minecraft, "version");
    if (mcVersion.empty()) {
        return bad("the Minecraft version is missing.");
    }
    if (mcVersion.ends_with('.')) {
        mcVersion.erase(mcVersion.find_last_not_of('.') + 1);
        plan.warnings.push_back("Mysterious trailing dots removed from Minecraft version while importing pack.");
    }
    plan.components.emplace_back("net.minecraft", mcVersion);

    // the last recognized loader wins, as in Prism
    std::string loaderUid;
    std::string loaderVersion;
    if (const auto loaders = minecraft->find("modLoaders"); loaders != minecraft->end() && loaders->is_array()) {
        for (const auto& loader : *loaders) {
            const auto id = core::value<std::string>(loader, "id");
            const auto dash = id.find('-');
            const auto known = dash == std::string::npos
                                   ? meta::loaders().end()
                                   : std::ranges::find(meta::loaders(), id.substr(0, dash), &meta::Loader::platformName);
            if (known == meta::loaders().end()) {
                plan.warnings.push_back("Unknown mod loader in manifest: " + id);
                continue;
            }
            loaderUid = known->uid;
            loaderVersion = id.substr(dash + 1);
            if (known->platformName == "neoforge" && loaderVersion.starts_with("1.20.1-")) {
                loaderVersion.erase(0, std::string_view("1.20.1-").size());
            }
        }
    }
    if (!loaderUid.empty()) {
        if (loaderVersion.empty()) {
            return core::fail("No loader version set for modpack!");
        }
        plan.components.emplace_back(loaderUid, loaderVersion == "recommended" ? std::string() : loaderVersion);
    }

    if (const auto files = manifest.find("files"); files != manifest.end() && files->is_array()) {
        for (const auto& file : *files) {
            const auto number = [&](const char* key) {
                const auto it = file.is_object() ? file.find(key) : file.end();
                if (it == file.end() || !(it->is_number_integer() || it->is_string())) {
                    return std::string();
                }
                return it->is_string() ? it->get<std::string>() : std::to_string(it->get<std::int64_t>());
            };
            CurseFileRef ref{ number("projectID"), number("fileID"), core::value<bool>(file, "required", true), {}, {} };
            if (ref.projectId.empty() || ref.fileId.empty()) {
                return bad("a file has no projectID or fileID.");
            }
            if (std::ranges::find(plan.curseFiles, ref.fileId, &CurseFileRef::fileId) == plan.curseFiles.end()) {
                plan.curseFiles.push_back(std::move(ref));
            }
        }
    }

    const auto overrides = core::value<std::string>(manifest, "overrides", "overrides");
    if (!overrides.empty()) {
        if (!staysInside(overrides)) {
            return core::fail("The overrides has a path that leads to an arbitrary location (" + overrides +
                              "). This is a security risk and isn't allowed.");
        }
        plan.overrides.push_back(overrides);
    }
    return plan;
}

std::string curseFolder(int classId)
{
    switch (classId) {
        case 17:
            return "saves";
        case 6945:
            return "datapacks";
        case 12:
            return "resourcepacks";
        case 6552:
            return "shaderpacks";
        default:
            return "mods";
    }
}

core::Status resolveCurseFiles(Plan& plan, const std::vector<FileVersion>& files, const std::map<std::string, CurseProject>& projects)
{
    std::vector<std::string> missing;
    for (const auto& ref : plan.curseFiles) {
        const auto version = std::ranges::find_if(files, [&](const FileVersion& v) { return v.id == ref.fileId; });
        if (version == files.end()) {
            missing.push_back("file " + ref.fileId + " of project " + ref.projectId);
            continue;
        }
        const auto project = projects.find(ref.projectId);
        const auto folder = !ref.folder.empty() ? ref.folder : curseFolder(project == projects.end() ? 0 : project->second.classId);
        PlannedFile file;
        const auto name = !ref.fileName.empty() ? ref.fileName : version->fileName;
        file.path = folder + "/" + name;
        if (name.empty() || name.find('/') != std::string::npos || !staysInside(file.path)) {
            return core::fail("The modpack is trying to download a file outside of the instance folder (" + file.path +
                              "). This is a security risk and isn't allowed.");
        }
        if (!version->url.empty()) {
            file.urls.push_back(version->url);
        }
        file.sha1 = version->sha1;
        file.size = version->size > 0 ? version->size : -1;
        if (project != projects.end() && !project->second.websiteUrl.empty()) {
            file.websiteUrl = project->second.websiteUrl + "/download/" + ref.fileId;
        } else {
            file.websiteUrl = "https://www.curseforge.com/projects/" + ref.projectId;
        }
        plan.files.push_back(std::move(file));
    }
    if (!missing.empty()) {
        std::string list;
        for (const auto& item : missing) {
            list += (list.empty() ? "" : ", ") + item;
        }
        return core::fail("Couldn't find these files on CurseForge: " + list + ".");
    }
    plan.curseFiles.clear();
    return {};
}

}  // namespace content::imports
