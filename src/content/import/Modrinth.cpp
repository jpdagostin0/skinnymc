// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cctype>

#include "content/import/Planners.h"
#include "core/Json.h"
#include "meta/Meta.h"

namespace content::imports {

namespace {

/// "fabric-loader" -> "net.fabricmc.fabric-loader"; Modrinth sometimes adds "-loader" to the platform name.
std::string loaderUid(std::string name)
{
    if (name.ends_with("-loader")) {
        name.resize(name.size() - std::string_view("-loader").size());
    }
    for (const auto& loader : meta::loaders()) {
        if (loader.platformName == name) {
            return loader.uid;
        }
    }
    return {};
}

}  // namespace

core::Result<Plan> planModrinth(std::string_view indexJson)
{
    auto parsed = core::parseJson(indexJson, "modrinth.index.json");
    if (!parsed) {
        return core::fail(std::move(parsed).error());
    }
    const auto& index = *parsed;
    const auto bad = [](const std::string& why) { return core::fail("Couldn't understand the pack index: " + why); };
    if (!index.is_object()) {
        return bad("it isn't a JSON object.");
    }
    if (const auto format = core::value<int>(index, "formatVersion", -1); format != 1) {
        return bad("unknown format version " + std::to_string(format) + ".");
    }
    if (const auto game = core::value<std::string>(index, "game"); game != "minecraft") {
        return bad("unknown game \"" + game + "\".");
    }

    Plan plan;
    plan.type = PackType::Modrinth;
    plan.name = core::value<std::string>(index, "name", "Modrinth pack");
    plan.version = core::value<std::string>(index, "versionId");
    plan.indexFolder = "mrpack";
    plan.indexName = "modrinth.index.json";
    plan.indexText = std::string(indexJson);
    plan.overrides = { "overrides", "client-overrides" };

    const auto files = index.find("files");
    if (files == index.end() || !files->is_array()) {
        return bad("\"files\" is missing.");
    }
    std::vector<PlannedFile> optional;
    for (const auto& entry : *files) {
        PlannedFile file;
        file.path = core::value<std::string>(entry, "path");
        std::ranges::replace(file.path, '\\', '/');
        if (file.path.empty()) {
            return bad("a file has no path.");
        }
        bool required = true;
        if (const auto env = entry.find("env"); entry.is_object() && env != entry.end() && env->is_object() && !env->empty()) {
            const auto client = core::value<std::string>(*env, "client", "unsupported");
            if (client == "unsupported") {
                continue;
            }
            required = client != "optional";
        }
        if (!staysInside(file.path)) {
            return core::fail("One of the files has a path that leads to an arbitrary location (" + file.path +
                              "). This is a security risk and isn't allowed.");
        }
        const auto hashes = entry.find("hashes");
        if (hashes == entry.end() || !hashes->is_object() || core::value<std::string>(*hashes, "sha512").empty()) {
            return bad("the file " + file.path + " has no sha512 hash.");
        }
        file.sha512 = core::value<std::string>(*hashes, "sha512");
        file.sha1 = core::value<std::string>(*hashes, "sha1");
        std::ranges::transform(file.sha512, file.sha512.begin(), [](unsigned char c) { return std::tolower(c); });
        std::ranges::transform(file.sha1, file.sha1.begin(), [](unsigned char c) { return std::tolower(c); });
        file.size = core::value<std::int64_t>(entry, "fileSize", -1);
        if (const auto downloads = entry.find("downloads"); downloads != entry.end() && downloads->is_array()) {
            for (const auto& url : *downloads) {
                if (url.is_string() && (url.get<std::string>().starts_with("https://") || url.get<std::string>().starts_with("http://"))) {
                    file.urls.push_back(url.get<std::string>());
                }
            }
        }
        if (file.urls.empty()) {
            return core::fail("The file '" + file.path + "' is missing a download link. This is invalid in the pack format.");
        }
        (required ? plan.files : optional).push_back(std::move(file));
    }
    // optional files come last, installed like Prism does by default
    std::ranges::move(optional, std::back_inserter(plan.files));

    const auto dependencies = index.find("dependencies");
    if (dependencies == index.end() || !dependencies->is_object()) {
        return bad("\"dependencies\" is missing.");
    }
    std::string minecraft;
    std::vector<std::pair<std::string, std::string>> loaders;
    for (const auto& [name, version] : dependencies->items()) {
        if (!version.is_string()) {
            return bad("the version of " + name + " isn't a string.");
        }
        if (name == "minecraft") {
            minecraft = version.get<std::string>();
            continue;
        }
        const auto uid = loaderUid(name);
        if (uid.empty()) {
            return bad("dependency '" + name + "' is not recognized.");
        }
        loaders.emplace_back(uid, version.get<std::string>());
    }
    if (minecraft.empty()) {
        return bad("it doesn't say which Minecraft version it needs.");
    }
    plan.components.emplace_back("net.minecraft", minecraft);
    std::ranges::move(loaders, std::back_inserter(plan.components));
    return plan;
}

}  // namespace content::imports
