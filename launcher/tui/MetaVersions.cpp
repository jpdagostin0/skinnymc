// SPDX-License-Identifier: GPL-3.0-only
#include "tui/MetaVersions.h"

#include <algorithm>
#include <memory>

#include "Application.h"
#include "Version.h"
#include "meta/Index.h"

namespace MetaVersions {

void load(const Meta::VersionList::Ptr& list, QObject* context, std::function<void(const QString& error)> done)
{
    if (list->isLoaded()) {
        done({});
        return;
    }
    // the task is deleted later (shared_qobject_ptr), so dropping it inside its own signal is fine
    auto task = std::make_shared<Task::Ptr>(list->getLoadTask());
    QObject::connect(task->get(), &Task::finished, context, [task, done = std::move(done)] {
        const QString error = (*task)->wasSuccessful() ? QString() : (*task)->failReason();
        task->reset();
        done(error);
    });
    (*task)->start();
}

Meta::Version::Ptr pickLoaderVersion(const Meta::VersionList::Ptr& list, const QString& minecraft)
{
    Meta::Version::Ptr firstCompatible;
    for (const auto& version : list->versions()) {
        const auto& reqs = version->requiredSet();
        const auto parent = std::ranges::find_if(reqs, [](const Meta::Require& req) { return req.uid == "net.minecraft"; });
        if (parent != reqs.end() && parent->equalsVersion != minecraft) {
            continue;
        }
        if (version->isRecommended()) {
            return version;
        }
        if (!firstCompatible) {
            firstCompatible = version;
        }
    }
    return firstCompatible;
}

std::vector<ModLoaderType> loadersFor(const QString& minecraft)
{
    const ::Version minecraftVersion(minecraft);
    std::vector<ModLoaderType> loaders;
    for (const auto loader : ModLoaderType::all()) {
        const auto uid = loader.componentId();
        const auto minimum = loader.minGameVersion();
        if (uid && APPLICATION->metadataIndex()->hasUid(*uid) && !(minimum && minecraftVersion < *minimum)) {
            loaders.push_back(loader);
        }
    }
    return loaders;
}

}  // namespace MetaVersions
