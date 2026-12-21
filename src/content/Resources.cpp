// SPDX-License-Identifier: GPL-3.0-only
#include "content/Resources.h"

#include <algorithm>
#include <map>

#include "content/ModInfo.h"
#include "content/PackMeta.h"
#include "content/Packwiz.h"
#include "core/Fs.h"
#include "core/Zip.h"

namespace content {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view s_disabled = ".disabled";

std::string lower(std::string text)
{
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string withoutSuffix(std::string name, std::string_view suffix)
{
    if (name.ends_with(suffix)) {
        name.resize(name.size() - suffix.size());
    }
    return name;
}

/// The extensions a kind's folder holds as files (anything else, like shader option .txt files, is skipped).
bool isCandidateFile(Kind kind, const std::string& name)
{
    const auto base = lower(withoutSuffix(name, s_disabled));
    if (kind == Kind::Mod) {
        return base.ends_with(".jar") || base.ends_with(".zip") || base.ends_with(".litemod");
    }
    return base.ends_with(".zip");
}

/// Prism's sort key: case-insensitive, ignoring a leading "the ".
std::string sortKey(const std::string& name)
{
    auto key = lower(name);
    for (const std::string_view prefix : { "the ", "teh " }) {
        if (key.starts_with(prefix)) {
            key.erase(0, key.find_first_not_of(' ', prefix.size()));
            break;
        }
    }
    return key;
}

void apply(LocalResource& resource, const modinfo::Details& details)
{
    resource.name = details.name;
    resource.modId = details.modId;
    resource.version = details.version;
    resource.description = details.description;
    resource.authors = details.authors;
    resource.iconEntry = details.iconFile;
}

/// Reads a mod jar's metadata the way Prism does: the first metadata file in archive order wins, except that
/// a mods.toml whose version is "${file.jarVersion}" takes the version from MANIFEST.MF.
void readModArchive(LocalResource& resource)
{
    const auto& file = resource.file;
    const auto entries = core::zip::list(file);
    if (!entries) {
        return;
    }
    const auto read = [&file](const std::string& entry) { return core::zip::read(file, entry).value_or(std::string()); };
    if (lower(withoutSuffix(file.filename().string(), s_disabled)).ends_with(".litemod")) {
        if (std::ranges::any_of(*entries, [](const auto& e) { return e.name == "litemod.json"; })) {
            apply(resource, modinfo::readLiteMod(read("litemod.json")));
        }
        return;
    }

    std::optional<modinfo::Details> details;
    std::string manifestVersion;
    for (const auto& entry : *entries) {
        const auto& name = entry.name;
        if (name == "META-INF/mods.toml" || name == "META-INF/neoforge.mods.toml") {
            details = modinfo::readModsToml(read(name));
            if (details->version != "${file.jarVersion}") {
                break;
            }
            if (!manifestVersion.empty()) {
                details->version = manifestVersion;
                break;
            }
        } else if (name == "META-INF/MANIFEST.MF") {
            manifestVersion = modinfo::manifestVersion(read(name));
            if (details) {
                details->version = manifestVersion;
                break;
            }
        } else if (name == "mcmod.info") {
            details = modinfo::readMcModInfo(read(name));
            break;
        } else if (name == "quilt.mod.json") {
            details = modinfo::readQuilt(read(name));
            break;
        } else if (name == "fabric.mod.json") {
            details = modinfo::readFabric(read(name));
            break;
        } else if (name == "forgeversion.properties") {
            details = modinfo::readForgeVersion(read(name));
            break;
        }
    }
    if (details) {
        apply(resource, *details);
    }
}

void readPack(LocalResource& resource, bool isDir)
{
    std::optional<std::string> mcmeta;
    bool hasIcon = false;
    if (isDir) {
        if (auto text = core::fs::readText(resource.file / "pack.mcmeta")) {
            mcmeta = std::move(*text);
        }
        std::error_code error;
        hasIcon = fs::is_regular_file(resource.file / "pack.png", error);
    } else if (const auto entries = core::zip::list(resource.file)) {
        for (const auto& entry : *entries) {
            if (entry.name == "pack.mcmeta") {
                mcmeta = core::zip::read(resource.file, entry.name).value_or(std::string());
            } else if (entry.name == "pack.png") {
                hasIcon = true;
            }
        }
    }
    if (mcmeta) {
        if (const auto info = packmeta::parse(*mcmeta)) {
            resource.description = info->description;
        }
    }
    if (hasIcon) {
        resource.iconEntry = "pack.png";
    }
}

/// The file name without ".disabled" and without its archive extension (Prism's Resource::name()).
std::string baseNameOf(const std::string& realName, bool isDir)
{
    if (isDir) {
        return realName;
    }
    for (const std::string_view extension : { ".zip", ".jar", ".litemod" }) {
        if (lower(realName).ends_with(extension)) {
            return realName.substr(0, realName.size() - extension.size());
        }
    }
    return realName;
}

}  // namespace

fs::path folder(const instances::Instance& instance, Kind kind)
{
    switch (kind) {
        case Kind::ResourcePack: return instance.gameDir() / "resourcepacks";
        case Kind::ShaderPack: return instance.gameDir() / "shaderpacks";
        default: return instance.gameDir() / "mods";
    }
}

core::Result<std::vector<LocalResource>> scan(const instances::Instance& instance, Kind kind)
{
    const auto dir = folder(instance, kind);
    std::vector<LocalResource> resources;
    std::error_code error;
    if (!fs::exists(dir, error)) {
        return resources;
    }

    std::map<std::string, packwiz::Entry> metadata;  // by file name
    for (auto& entry : packwiz::readAll(dir)) {
        metadata.emplace(entry.filename, std::move(entry));
    }

    fs::directory_iterator it(dir, error);
    if (error) {
        return core::fail("Couldn't read the folder " + dir.string() + ": " + error.message() + ".");
    }
    for (const auto& item : it) {
        const auto fileName = item.path().filename().string();
        const bool isDir = item.is_directory(error);
        if (fileName.starts_with('.') || (!isDir && !isCandidateFile(kind, fileName))) {
            continue;
        }
        LocalResource resource;
        resource.file = item.path();
        resource.kind = kind;
        resource.enabled = isDir || !fileName.ends_with(s_disabled);
        const auto realName = isDir ? fileName : withoutSuffix(fileName, s_disabled);

        // Prism reads mod metadata from archives only; folder mods show their folder name
        if (kind == Kind::Mod && !isDir) {
            readModArchive(resource);
        } else if (kind == Kind::ResourcePack) {
            readPack(resource, isDir);
        }

        auto baseName = baseNameOf(realName, isDir);
        if (const auto found = metadata.find(realName); found != metadata.end()) {
            const auto& entry = found->second;
            resource.platform = PlatformInfo{ .provider = entry.provider, .projectId = entry.projectId, .versionId = entry.fileId, .slug = entry.slug };
            if (!entry.name.empty()) {
                baseName = entry.name;
            }
        }
        if (resource.name.empty()) {
            resource.name = baseName;
        }
        if (kind == Kind::Mod && resource.modId.empty()) {
            resource.modId = baseName;
        }
        resources.push_back(std::move(resource));
    }
    std::ranges::sort(resources, [](const LocalResource& a, const LocalResource& b) {
        const auto keyA = sortKey(a.name);
        const auto keyB = sortKey(b.name);
        return keyA != keyB ? keyA < keyB : a.file.filename() < b.file.filename();
    });
    return resources;
}

core::Status setEnabled(LocalResource& resource, bool enabled)
{
    if (resource.enabled == enabled) {
        return {};
    }
    std::error_code error;
    if (fs::is_directory(resource.file, error)) {
        return core::fail("Folders can't be disabled; move " + resource.name + " out of the folder instead.");
    }
    const auto name = resource.file.filename().string();
    const auto target = resource.file.parent_path() / (enabled ? withoutSuffix(name, s_disabled) : name + std::string(s_disabled));
    if (fs::exists(target, error)) {
        return core::fail("Couldn't " + std::string(enabled ? "enable " : "disable ") + resource.name + ": " + target.filename().string() +
                          " already exists.");
    }
    fs::rename(resource.file, target, error);
    if (error) {
        return core::fail("Couldn't rename " + name + ": " + error.message() + ".");
    }
    resource.file = target;
    resource.enabled = enabled;
    return {};
}

core::Status remove(const instances::Instance& instance, const LocalResource& resource)
{
    const auto dir = folder(instance, resource.kind);
    std::string slug;
    if (resource.platform) {
        slug = resource.platform->slug;
    } else {
        const auto realName = withoutSuffix(resource.file.filename().string(), s_disabled);
        for (const auto& entry : packwiz::readAll(dir)) {
            if (entry.filename == realName) {
                slug = entry.slug;
                break;
            }
        }
    }
    if (auto removed = core::fs::removeAll(resource.file); !removed) {
        return core::fail("Couldn't delete " + resource.name + ": " + removed.error());
    }
    if (!slug.empty()) {
        SKINNY_TRY(packwiz::remove(dir, slug));
    }
    return {};
}

core::Result<std::string> iconData(const LocalResource& resource)
{
    if (resource.iconEntry.empty()) {
        return core::fail(resource.name + " has no icon.");
    }
    auto entry = resource.iconEntry;
    while (entry.starts_with('/') || entry.starts_with("./")) {
        entry.erase(0, entry.starts_with('/') ? 1 : 2);
    }
    std::error_code error;
    if (fs::is_directory(resource.file, error)) {
        return core::fs::readText(resource.file / entry);
    }
    return core::zip::read(resource.file, entry);
}

}  // namespace content
