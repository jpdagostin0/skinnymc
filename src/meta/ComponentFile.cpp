// SPDX-License-Identifier: GPL-3.0-only
#include "meta/ComponentFile.h"

#include "core/Json.h"
#include "meta/Meta.h"

namespace meta {

std::filesystem::path customPatchPath(const std::filesystem::path& instanceDir, const std::string& uid)
{
    return instanceDir / "patches" / (uid + ".json");
}

core::Result<LoadedComponent> loadComponentFile(const std::filesystem::path& instanceDir, const std::string& uid, const std::string& version,
                                                core::Job& job)
{
    const auto patch = customPatchPath(instanceDir, uid);
    std::error_code error;
    if (std::filesystem::is_regular_file(patch, error)) {
        auto json = core::readJson(patch);
        if (!json) {
            return core::fail(json.error());
        }
        auto file = parseVersionFile(*json, "The custom version file of " + displayName(uid));
        if (!file) {
            return core::fail(file.error());
        }
        // Prism forces the uid of a patch to its file name
        file->uid = uid;
        return LoadedComponent{ std::move(*file), true };
    }
    if (version.empty()) {
        return core::fail(displayName(uid) + " has no version set.");
    }
    auto json = versionFile(uid, version, job);
    if (!json) {
        return core::fail(json.error());
    }
    auto file = parseVersionFile(*json, "The metadata of " + displayName(uid) + " " + version);
    if (!file) {
        return core::fail(file.error());
    }
    return LoadedComponent{ std::move(*file), false };
}

}  // namespace meta
