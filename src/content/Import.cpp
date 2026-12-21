// SPDX-License-Identifier: GPL-3.0-only
#include "content/Import.h"

#include <optional>
#include <regex>

#include "content/import/Apply.h"
#include "content/import/Detect.h"
#include "content/import/Planners.h"
#include "core/Fs.h"
#include "core/Hash.h"
#include "core/Paths.h"
#include "core/Zip.h"
#include "net/Http.h"

namespace content {

namespace {

namespace fs = std::filesystem;
using imports::ManagedPack;
using imports::PackType;
using imports::Plan;

bool isUrl(const std::string& source)
{
    return source.starts_with("https://") || source.starts_with("http://");
}

/// The URL without query and fragment.
std::string urlPath(const std::string& url)
{
    return url.substr(0, url.find_first_of("?#"));
}

/// Removes a downloaded archive when the import is done, whatever the outcome.
struct TempFile {
    fs::path path;
    TempFile(fs::path file) : path(std::move(file)) {}
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;
    ~TempFile()
    {
        std::error_code error;
        fs::remove(path, error);
    }
};

core::Status downloadTo(net::Download download, core::Job& job)
{
    job.step("import", "Downloading " + download.url);
    std::vector<net::Download> downloads;
    downloads.push_back(std::move(download));
    return net::downloadAll(std::move(downloads), job, "modpacks");
}

/// \a managed: what is known about the pack's origin; fields left empty are filled from the pack.
core::Result<std::shared_ptr<instances::Instance>> importPlan(Plan plan, const fs::path& archive, const std::string& name,
                                                              std::optional<ManagedPack> managed, core::Job& job)
{
    for (const auto& warning : plan.warnings) {
        job.warn(warning);
    }
    if (plan.type == PackType::Modrinth || plan.type == PackType::CurseForge) {
        if (!managed) {
            // Prism marks packs imported from a file as managed too, just without ids
            managed = ManagedPack{ plan.type == PackType::Modrinth ? "modrinth" : "flame", {}, name.empty() ? plan.name : name, {}, {} };
        } else if (managed->name.empty()) {
            managed->name = plan.name;
            managed->versionId = plan.version;
            managed->versionName = plan.version;
        }
        plan.managed = std::move(managed);
    }
    SKINNY_TRY(imports::resolveCurseForge(plan, job));
    SKINNY_TRY(imports::locateBlockedFiles(plan, imports::downloadDirs()));
    return imports::apply(plan, archive, name, job);
}

core::Result<std::shared_ptr<instances::Instance>> importArchive(const fs::path& archive, const std::string& name,
                                                                 std::optional<ManagedPack> managed, core::Job& job)
{
    job.step("import", "Reading " + archive.filename().string());
    auto entries = core::zip::list(archive);
    if (!entries) {
        return core::fail("Couldn't open the modpack " + archive.string() + ": " + entries.error());
    }
    auto detected = imports::detect(*entries);
    if (!detected) {
        return core::fail(std::move(detected).error());
    }
    core::Result<Plan> plan = core::fail("The archive isn't a modpack SkinnyMC knows.");
    if (detected->type == PackType::Prism) {
        plan = imports::planPrism(archive, detected->root);
    } else {
        const bool modrinth = detected->type == PackType::Modrinth;
        auto index = core::zip::read(archive, modrinth ? "modrinth.index.json" : "manifest.json");
        if (!index) {
            return core::fail(std::move(index).error());
        }
        plan = modrinth ? imports::planModrinth(*index) : imports::planCurseForge(*index);
    }
    if (!plan) {
        return core::fail(std::move(plan).error());
    }
    return importPlan(std::move(*plan), archive, name, std::move(managed), job);
}

core::Result<std::shared_ptr<instances::Instance>> importPackwiz(const std::string& location, const std::string& name, core::Job& job)
{
    const imports::Fetch fetch = [&job](const std::string& where) -> core::Result<std::string> {
        if (isUrl(where)) {
            return net::get(where, {}, &job);
        }
        return core::fs::readText(where);
    };
    auto plan = imports::planPackwiz(location, fetch, job);
    if (!plan) {
        return core::fail(std::move(plan).error());
    }
    return importPlan(std::move(*plan), {}, name, std::nullopt, job);
}

/// modrinth.com/modpack/<slug>[/version/<version>]: that version, else the newest.
core::Result<std::shared_ptr<instances::Instance>> importModrinthPage(const std::string& slug, const std::string& wanted,
                                                                      const std::string& name, core::Job& job)
{
    auto found = project(Provider::Modrinth, slug, job);
    if (!found) {
        return core::fail(std::move(found).error());
    }
    auto list = versions(Provider::Modrinth, found->id, Kind::Modpack, {}, {}, job);
    if (!list) {
        return core::fail(std::move(list).error());
    }
    const auto version = std::ranges::find_if(*list, [&](const FileVersion& v) {
        return wanted.empty() || v.id == wanted || v.versionNumber == wanted;
    });
    if (version == list->end()) {
        return core::fail(wanted.empty() ? found->name + " has no versions to install." : found->name + " has no version \"" + wanted + "\".");
    }
    auto instance = installModpack(*found, *version, job);
    if (instance && !name.empty()) {
        SKINNY_TRY((*instance)->setName(name));
    }
    return instance;
}

}  // namespace

core::Result<std::shared_ptr<instances::Instance>> importInstance(const std::string& source, core::Job& job, const std::string& name)
{
    if (!isUrl(source)) {
        const fs::path path(source);
        std::error_code error;
        if (!fs::is_regular_file(path, error)) {
            return core::fail("There is no file " + source + ".");
        }
        if (path.extension() == ".toml") {
            return importPackwiz(fs::absolute(path, error).string(), name, job);
        }
        return importArchive(path, name, std::nullopt, job);
    }

    static const std::regex modrinthPage(R"(^https?://(?:www\.)?modrinth\.com/modpack/([^/?#]+)(?:/version/([^/?#]+))?/?(?:[?#].*)?$)");
    if (std::smatch match; std::regex_match(source, match, modrinthPage)) {
        return importModrinthPage(match[1].str(), match[2].str(), name, job);
    }
    const auto path = urlPath(source);
    if (path.ends_with(".toml")) {
        return importPackwiz(source, name, job);
    }

    std::optional<ManagedPack> managed;
    // a Modrinth CDN link carries the project id (Prism reads it the same way)
    static const std::regex modrinthCdn(R"(data/([^/]*)/versions)");
    if (std::smatch match; std::regex_search(path, match, modrinthCdn)) {
        managed = ManagedPack{ "modrinth", match[1].str(), {}, {}, {} };
    }

    const auto fileName = core::fs::sanitizeName(fs::path(path).filename().string());
    const TempFile archive(core::paths::cache() / "imports" / (core::hash::sha1(source).substr(0, 12) + "-" + fileName));
    SKINNY_TRY(downloadTo({ source, archive.path, {}, {}, {}, -1, {} }, job));
    return importArchive(archive.path, name, std::move(managed), job);
}

core::Result<std::shared_ptr<instances::Instance>> installModpack(const Project& project, const FileVersion& version, core::Job& job)
{
    if (version.url.empty()) {
        return core::fail("The authors of " + project.name + " don't allow downloading it from other launchers. Download " +
                          version.fileName + " from CurseForge and import the file.");
    }
    const bool modrinth = project.provider == Provider::Modrinth;
    const auto fileName =
        core::fs::sanitizeName(version.fileName.empty() ? fs::path(urlPath(version.url)).filename().string() : version.fileName);
    const TempFile archive(core::paths::cache() / "imports" / (core::hash::sha1(version.url).substr(0, 12) + "-" + fileName));
    SKINNY_TRY(downloadTo({ version.url, archive.path, version.sha1, {}, version.sha512, version.size > 0 ? version.size : -1, {} }, job));
    ManagedPack managed{ modrinth ? "modrinth" : "flame", project.id, project.name, version.id,
                         version.versionNumber.empty() ? version.name : version.versionNumber };
    return importArchive(archive.path, {}, std::move(managed), job);
}

}  // namespace content
