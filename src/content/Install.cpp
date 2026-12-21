// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <array>
#include <set>

#include "content/CurseForge.h"
#include "content/Modrinth.h"
#include "content/Packwiz.h"
#include "content/Platforms.h"
#include "core/Config.h"
#include "core/Fs.h"
#include "net/Http.h"

namespace content {

namespace fs = std::filesystem;

namespace {

/// Prism's getOverrideDeps: the Fabric and Quilt flavours of the same library, per platform.
struct OverrideDependency {
    Provider provider;
    std::string_view quilt;
    std::string_view fabric;
};
constexpr std::array<OverrideDependency, 4> s_overrides = { {
    { Provider::CurseForge, "634179", "306612" },  // (Quilted) Fabric API
    { Provider::CurseForge, "720410", "308769" },  // Kotlin libraries
    { Provider::Modrinth, "qvIfYCYJ", "P7dR8mSH" },
    { Provider::Modrinth, "lwVhp9o5", "Ha28R6CL" },
} };

std::string providerKey(Provider provider)
{
    return provider == Provider::Modrinth ? "modrinth" : "curseforge";
}

bool contains(const std::vector<std::string>& list, const std::string& item)
{
    return std::ranges::find(list, item) != list.end();
}

/// One install() call: the instance's game version and loaders, and what it has installed so far.
struct Session {
    Kind kind;
    fs::path dir;
    std::string minecraftVersion;
    std::vector<std::string> loaders;
    std::set<std::string> handled;  ///< "<provider>:<projectId>"
    core::Job& job;
};

core::Result<remote::ProjectInfo> fetchProject(Provider provider, const std::string& id, core::Job& job)
{
    return provider == Provider::Modrinth ? modrinth::project(id, job) : curseforge::project(id, job);
}

core::Result<std::vector<remote::File>> fetchVersions(Provider provider, const std::string& projectId, const Session& session)
{
    return provider == Provider::Modrinth ? modrinth::versions(projectId, session.kind, session.minecraftVersion, session.loaders, session.job)
                                          : curseforge::versions(projectId, session.kind, session.minecraftVersion, session.loaders, session.job);
}

core::Result<remote::File> fetchFile(Provider provider, const std::string& fileId, core::Job& job)
{
    auto found = provider == Provider::Modrinth ? modrinth::versionsById({ fileId }, job) : curseforge::filesById({ fileId }, job);
    if (!found) {
        return core::fail(found.error());
    }
    if (found->empty()) {
        return core::fail("The file " + fileId + " doesn't exist on " + providerName(provider) + ".");
    }
    return std::move(found->front());
}

/// The newest release, else beta, else alpha, among files that \a accept (files are newest first).
template <typename Accept>
std::optional<remote::File> pick(const std::vector<remote::File>& files, Accept accept)
{
    for (const std::string_view type : { "release", "beta", "alpha" }) {
        for (const auto& file : files) {
            if (file.version.releaseType == type && accept(file)) {
                return file;
            }
        }
    }
    return std::nullopt;
}

/// Prism stores the IndexedVersionType name ("Release", ...).
std::string releaseTypeName(const std::string& type)
{
    if (type.empty()) {
        return "Unknown";
    }
    auto name = type;
    name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    return name;
}

/// Downloads \a file into the kind's folder, removes the older file of the same project and writes the .pw.toml.
core::Status installFile(Session& session, const remote::ProjectInfo& info, const remote::File& file)
{
    const auto& project = info.project;
    const auto& version = file.version;
    session.handled.insert(providerKey(project.provider) + ":" + project.id);
    if (version.url.empty()) {
        const auto website = info.websiteUrl.empty() ? curseforge::websiteUrl(session.kind, project.slug) : info.websiteUrl;
        return core::fail(project.name + " must be downloaded by hand from " + website + " (its author doesn't allow other launchers to download it).");
    }
    session.job.step("install", "Installing " + project.name + " " + version.versionNumber);

    auto old = packwiz::findByProject(session.dir, providerKey(project.provider), project.id);
    if (!old) {
        old = packwiz::find(session.dir, project.slug);
    }

    net::Download download{ .url = version.url, .target = session.dir / version.fileName, .sha1 = version.sha1, .sha512 = version.sha512 };
    if (version.size > 0) {
        download.size = version.size;
    }
    auto child = session.job.child("install/");
    if (auto downloaded = net::downloadAll({ download }, child, project.name); !downloaded) {
        return core::fail("Couldn't download " + project.name + ": " + downloaded.error());
    }

    if (old && old->filename != version.fileName) {
        for (const auto& name : { old->filename, old->filename + ".disabled" }) {
            SKINNY_TRY(core::fs::removeAll(session.dir / name));
        }
        // shader packs keep their options in "<file>.txt"
        std::error_code error;
        const auto oldConfig = session.dir / (old->filename + ".txt");
        const auto newConfig = session.dir / (version.fileName + ".txt");
        if (session.kind == Kind::ShaderPack && fs::exists(oldConfig, error) && !fs::exists(newConfig, error)) {
            fs::rename(oldConfig, newConfig, error);
            if (error) {
                session.job.warn("Couldn't rename the shader options " + oldConfig.filename().string() + ": " + error.message() + ".");
            }
        }
    }
    if (old && old->slug != project.slug) {
        SKINNY_TRY(packwiz::remove(session.dir, old->slug));
    }

    packwiz::Entry entry;
    entry.slug = project.slug.empty() ? old.value_or(packwiz::Entry{}).slug : project.slug;
    entry.name = project.name;
    entry.filename = version.fileName;
    entry.side = file.side.empty() ? info.side : file.side;
    entry.loaders = version.loaders;
    entry.mcVersions = version.minecraftVersions;
    entry.releaseType = releaseTypeName(version.releaseType);
    entry.versionNumber = version.versionNumber;
    entry.dependencies = file.dependencies;
    entry.mode = project.provider == Provider::CurseForge ? "metadata:curseforge" : "url";
    entry.url = project.provider == Provider::CurseForge ? "" : version.url;
    entry.hashFormat = file.hashFormat;
    entry.hash = file.hash;
    entry.provider = providerKey(project.provider);
    entry.projectId = project.id;
    entry.fileId = version.id;
    if (auto written = packwiz::write(session.dir, entry); !written) {
        session.job.warn(written.error());
    }
    session.job.info("Installed " + project.name + " " + version.versionNumber + ".");
    return {};
}

/// The Fabric/Quilt flavour of a library that fits the instance's loader.
std::string overrideFor(const Session& session, Provider provider, const std::string& projectId)
{
    const bool quilt = contains(session.loaders, "quilt");
    if (!quilt && !contains(session.loaders, "fabric")) {
        return projectId;
    }
    for (const auto& entry : s_overrides) {
        if (entry.provider == provider && projectId == (quilt ? entry.fabric : entry.quilt)) {
            return std::string(quilt ? entry.quilt : entry.fabric);
        }
    }
    return projectId;
}

bool isInstalled(const Session& session, Provider provider, const std::string& projectId)
{
    return session.handled.contains(providerKey(provider) + ":" + projectId) ||
           packwiz::findByProject(session.dir, providerKey(provider), projectId).has_value();
}

/// Prism's GetModDependenciesTask: required dependencies that aren't installed, recursively.
core::Status installDependencies(Session& session, Provider provider, const remote::File& parent)
{
    for (const auto& dependency : parent.dependencies) {
        if (session.job.cancelled()) {
            return core::fail("Cancelled.");
        }
        if (dependency.type != "REQUIRED") {
            continue;
        }
        auto projectId = overrideFor(session, provider, dependency.addonId);
        std::optional<remote::File> file;
        // a Modrinth dependency may name only a version; an overridden one never keeps it
        if (!dependency.version.empty() && projectId == dependency.addonId) {
            auto exact = fetchFile(provider, dependency.version, session.job);
            if (!exact) {
                session.job.warn("Couldn't load a dependency of " + parent.version.name + ": " + exact.error());
                continue;
            }
            projectId = exact->version.projectId;
            file = std::move(*exact);
        }
        if (projectId.empty() || isInstalled(session, provider, projectId)) {
            continue;
        }
        auto info = fetchProject(provider, projectId, session.job);
        if (!info) {
            session.job.warn("Couldn't load a dependency of " + parent.version.name + ": " + info.error());
            continue;
        }
        if (!file) {
            const auto candidates = fetchVersions(provider, projectId, session);
            if (!candidates) {
                return core::fail(candidates.error());
            }
            // without a known game version, the dependency must at least fit the mod that needs it
            const auto& wanted = parent.version;
            file = pick(*candidates, [&](const remote::File& candidate) {
                if (!session.minecraftVersion.empty()) {
                    return true;
                }
                const auto& versions = candidate.version.minecraftVersions;
                const auto& loaders = candidate.version.loaders;
                const bool versionFits = std::ranges::any_of(versions, [&](const auto& v) { return contains(wanted.minecraftVersions, v); });
                const bool loaderFits = loaders.empty() || std::ranges::any_of(loaders, [&](const auto& l) { return contains(wanted.loaders, l); });
                return versionFits && loaderFits;
            });
            if (!file) {
                session.job.warn("No compatible version of " + info->project.name + " (needed by " + parent.version.name + ") was found.");
                session.handled.insert(providerKey(provider) + ":" + projectId);
                continue;
            }
        }
        SKINNY_TRY(installFile(session, *info, *file));
        SKINNY_TRY(installDependencies(session, provider, *file));
    }
    return {};
}

}  // namespace

core::Status install(const instances::Instance& instance, const Project& project, Kind kind, core::Job& job, std::optional<FileVersion> version)
{
    if (kind == Kind::Modpack) {
        return core::fail("Modpacks are imported as new instances, not installed into one.");
    }
    Session session{ .kind = kind, .dir = folder(instance, kind), .minecraftVersion = {}, .loaders = {}, .handled = {}, .job = job };
    if (const auto profile = instance.profile()) {
        session.minecraftVersion = profile->minecraftVersion();
        session.loaders = profile->loaders();
    }
    SKINNY_TRY(core::fs::ensureDir(session.dir));

    auto info = fetchProject(project.provider, project.id, job);
    if (!info) {
        return core::fail(info.error());
    }
    std::optional<remote::File> file;
    if (version) {
        auto exact = fetchFile(project.provider, version->id, job);
        if (!exact) {
            return core::fail(exact.error());
        }
        file = std::move(*exact);
    } else {
        const auto candidates = fetchVersions(project.provider, project.id, session);
        if (!candidates) {
            return core::fail(candidates.error());
        }
        file = pick(*candidates, [](const remote::File&) { return true; });
        if (!file) {
            const auto target = session.minecraftVersion.empty() ? std::string() : " for Minecraft " + session.minecraftVersion;
            return core::fail(project.name + " has no compatible version" + target + ".");
        }
    }
    SKINNY_TRY(installFile(session, *info, *file));
    if (kind == Kind::Mod && !core::globalConfig().getBool("ModDependenciesDisabled")) {
        SKINNY_TRY(installDependencies(session, project.provider, *file));
    }
    return {};
}

}  // namespace content
