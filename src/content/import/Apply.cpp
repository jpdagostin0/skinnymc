// SPDX-License-Identifier: GPL-3.0-only
#include "content/import/Apply.h"

#include <algorithm>

#include "core/Fs.h"
#include "core/Zip.h"
#include "instances/InstanceList.h"
#include "meta/Meta.h"
#include "net/Http.h"

namespace content::imports {

namespace {

namespace fs = std::filesystem;

bool isHttp(const std::string& url)
{
    return url.starts_with("https://") || url.starts_with("http://");
}

/// Copies the archive folder \a folder onto the game directory and lists what it copied in
/// <instance>/<indexFolder>/<listName>.txt (Prism's OverrideUtils, used when updating the pack).
core::Status applyOverrides(const Plan& plan, const fs::path& archive, const instances::Instance& instance, const std::string& folder,
                            core::Job& job)
{
    const auto prefix = folder + "/";
    std::string listed;
    auto entries = core::zip::list(archive);
    if (!entries) {
        return core::fail(std::move(entries).error());
    }
    const bool present = std::ranges::any_of(*entries, [&](const core::zip::Entry& e) { return e.name.starts_with(prefix); });
    if (!present) {
        if (plan.type == PackType::CurseForge) {
            job.warn("The specified overrides folder (" + folder + ") is missing. Maybe the modpack was already used before?");
        }
        return {};
    }
    job.step("import", "Copying " + folder);
    SKINNY_TRY(core::zip::extract(archive, instance.gameDir(), [&](const std::string& entry) -> std::string {
        if (!entry.starts_with(prefix) || entry.ends_with('/')) {
            return {};
        }
        auto relative = entry.substr(prefix.size());
        listed += relative + "\n";
        return relative;
    }));
    const auto listName = plan.type == PackType::CurseForge ? std::string("overrides") : folder;
    return core::fs::writeAtomic(instance.dir() / plan.indexFolder / (listName + ".txt"), listed);
}

core::Status applyComponents(const Plan& plan, const instances::Instance& instance, core::Job& job)
{
    if (plan.components.empty()) {
        return {};
    }
    job.step("import", "Setting up Minecraft and the mod loader");
    auto profile = instance.profile();
    if (!profile) {
        return core::fail(std::move(profile).error());
    }
    for (const auto& [uid, version] : plan.components) {
        auto chosen = version;
        if (chosen.empty()) {
            auto picked = meta::pickLoaderVersion(uid, plan.components.front().second, job);
            if (!picked) {
                return core::fail("Failed to find a version of " + meta::displayName(uid) + ": " + picked.error());
            }
            chosen = std::move(*picked);
        }
        profile->setComponent(uid, chosen);
    }
    return profile->resolve(job);
}

/// Downloads the planned files, falling back to each file's next URL for the ones that failed; copies
/// blocked files found on disk and files of local packwiz packs.
core::Status applyFiles(const Plan& plan, const instances::Instance& instance, core::Job& job)
{
    const auto gameDir = instance.gameDir();
    std::vector<const PlannedFile*> pending;
    for (const auto& file : plan.files) {
        const auto target = gameDir / file.path;
        if (!file.localSource.empty() || (!file.urls.empty() && !isHttp(file.urls.front()))) {
            const auto source = file.localSource.empty() ? fs::path(file.urls.front()) : file.localSource;
            SKINNY_TRY(core::fs::ensureDir(target.parent_path()));
            std::error_code error;
            fs::copy_file(source, target, fs::copy_options::overwrite_existing, error);
            if (error) {
                return core::fail("Couldn't copy " + source.string() + ": " + error.message() + ".");
            }
            job.info("Copied " + source.string());
        } else if (!file.urls.empty()) {
            pending.push_back(&file);
        }
    }
    for (std::size_t attempt = 0; !pending.empty(); ++attempt) {
        std::vector<net::Download> downloads;
        for (const auto* file : pending) {
            downloads.push_back({ file->urls[attempt], gameDir / file->path, file->sha1, file->sha256, file->sha512, file->size, {} });
        }
        auto status = net::downloadAll(std::move(downloads), job, "pack files");
        if (status || job.cancelled()) {
            return status;
        }
        std::vector<const PlannedFile*> retry;
        for (const auto* file : pending) {
            std::error_code error;
            if (!fs::exists(gameDir / file->path, error)) {
                if (attempt + 1 >= file->urls.size()) {
                    return status;
                }
                retry.push_back(file);
            }
        }
        job.warn("Retrying " + std::to_string(retry.size()) + " files from their other download links.");
        pending = std::move(retry);
    }
    return {};
}

core::Status fill(const Plan& plan, const fs::path& archive, instances::Instance& instance, const std::string& name, core::Job& job)
{
    if (plan.type == PackType::Prism) {
        // the archive brings its own instance.cfg; the instance keeps the fresh uuid createEmpty gave it
        const auto uuid = instance.config().getString("uuid");
        job.step("import", "Extracting the instance");
        SKINNY_TRY(core::zip::extract(archive, instance.dir(), [&](const std::string& entry) -> std::string {
            if (!entry.starts_with(plan.root) || entry.ends_with('/')) {
                return {};
            }
            return entry.substr(plan.root.size());
        }));
        SKINNY_TRY(instance.config().load());
        if (!uuid.empty()) {
            instance.config().set("uuid", uuid);
        }
        SKINNY_TRY(instance.setName(name));
        return applyComponents(plan, instance, job);
    }

    if (plan.managed) {
        instance.config().setBool("ManagedPack", true);
        instance.config().set("ManagedPackType", plan.managed->type);
        instance.config().set("ManagedPackID", plan.managed->id);
        instance.config().set("ManagedPackName", plan.managed->name);
        instance.config().set("ManagedPackVersionID", plan.managed->versionId);
        instance.config().set("ManagedPackVersionName", plan.managed->versionName);
    }
    SKINNY_TRY(applyComponents(plan, instance, job));
    if (!plan.indexFolder.empty()) {
        SKINNY_TRY(core::fs::writeAtomic(instance.dir() / plan.indexFolder / plan.indexName, plan.indexText));
    }
    SKINNY_TRY(core::fs::ensureDir(instance.gameDir()));
    for (const auto& folder : plan.overrides) {
        SKINNY_TRY(applyOverrides(plan, archive, instance, folder, job));
    }
    return applyFiles(plan, instance, job);
}

}  // namespace

core::Result<std::shared_ptr<instances::Instance>> apply(const Plan& plan, const fs::path& archive, const std::string& name, core::Job& job)
{
    const auto finalName = name.empty() ? plan.name : name;
    auto& list = instances::InstanceList::get();
    auto created = list.createEmpty(finalName);
    if (!created) {
        return core::fail("Couldn't create the instance: " + created.error());
    }
    auto instance = *created;
    if (auto status = fill(plan, archive, *instance, finalName, job); !status) {
        if (auto removed = list.remove(instance->id()); !removed) {
            job.warn("Couldn't remove the unfinished instance: " + removed.error());
        }
        return core::fail(std::move(status).error());
    }
    job.step("import", "Imported " + finalName);
    return instance;
}

}  // namespace content::imports
