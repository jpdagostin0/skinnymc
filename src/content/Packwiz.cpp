// SPDX-License-Identifier: GPL-3.0-only
#include "content/Packwiz.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <sstream>

#include "content/Toml.h"
#include "core/Fs.h"
#include "core/Version.h"

namespace content::packwiz {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view s_suffix = ".pw.toml";

/// Prism writes loaders in the order of its ModLoaderType enum.
constexpr std::array<std::string_view, 11> s_loaderOrder = { "neoforge", "forge", "liteloader", "fabric", "quilt", "babric",
                                                             "bta-babric", "legacy-fabric", "ornithe", "rift", "datapack" };

std::string lower(std::string text)
{
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string fileNameFor(const std::string& slug)
{
    return slug.ends_with(s_suffix) ? slug : slug + std::string(s_suffix);
}

/// The existing file in the index whose name matches \a name ignoring case, or \a name itself.
fs::path realPath(const fs::path& index, const std::string& name)
{
    std::error_code error;
    if (fs::exists(index / name, error)) {
        return index / name;
    }
    const auto wanted = lower(name);
    for (const auto& entry : fs::directory_iterator(index, error)) {
        if (lower(entry.path().filename().string()) == wanted) {
            return entry.path();
        }
    }
    return index / name;
}

std::vector<std::string> sortedVersions(std::vector<std::string> versions)
{
    std::ranges::sort(versions, [](const std::string& a, const std::string& b) {
        const auto order = core::Version(a) <=> core::Version(b);
        return order == std::strong_ordering::equal ? a < b : order == std::strong_ordering::less;
    });
    versions.erase(std::unique(versions.begin(), versions.end()), versions.end());
    return versions;
}

std::string nodeText(const toml::node* node)
{
    if (!node) {
        return {};
    }
    if (const auto* text = node->as_string()) {
        return text->get();
    }
    if (const auto* number = node->as_integer()) {
        return std::to_string(number->get());
    }
    return {};
}

std::int64_t toInt(const std::string& text)
{
    std::int64_t number = 0;
    std::from_chars(text.data(), text.data() + text.size(), number);
    return number;
}

}  // namespace

fs::path indexDir(const fs::path& folder)
{
    return folder / ".index";
}

core::Result<Entry> read(const fs::path& file)
{
    const auto text = core::fs::readText(file);
    if (!text) {
        return core::fail(text.error());
    }
    const auto parsed = toml_util::parse(*text);
    if (!parsed) {
        return core::fail("The metadata file " + file.string() + " isn't valid TOML.");
    }
    const auto& table = *parsed;
    Entry entry;
    entry.slug = file.filename().string();
    if (entry.slug.ends_with(s_suffix)) {
        entry.slug.resize(entry.slug.size() - s_suffix.size());
    }
    entry.name = toml_util::string(table, "name");
    entry.filename = toml_util::string(table, "filename");
    entry.side = toml_util::string(table, "side");
    entry.releaseType = toml_util::string(table, "x-prismlauncher-release-type");
    entry.versionNumber = toml_util::string(table, "x-prismlauncher-version-number");
    if (const auto* lock = table.get_as<bool>("x-prismlauncher-lock-update")) {
        entry.lockUpdate = lock->get();
    }
    if (const auto* loaders = table.get_as<toml::array>("x-prismlauncher-loaders")) {
        for (const auto& loader : *loaders) {
            if (const auto* name = loader.as_string()) {
                entry.loaders.push_back(name->get());
            }
        }
    }
    if (const auto* versions = table.get_as<toml::array>("x-prismlauncher-mc-versions")) {
        for (const auto& version : *versions) {
            if (const auto* name = version.as_string(); name && !name->get().empty()) {
                entry.mcVersions.push_back(name->get());
            }
        }
        entry.mcVersions = sortedVersions(std::move(entry.mcVersions));
    }

    const auto* download = table.get_as<toml::table>("download");
    if (!download) {
        return core::fail("The metadata file " + file.string() + " has no [download] section.");
    }
    entry.mode = toml_util::string(*download, "mode");
    entry.url = toml_util::string(*download, "url");
    entry.hashFormat = toml_util::string(*download, "hash-format");
    entry.hash = toml_util::string(*download, "hash");

    const auto* update = table.get_as<toml::table>("update");
    if (!update) {
        return core::fail("The metadata file " + file.string() + " has no [update] section.");
    }
    if (const auto* curseForge = update->get_as<toml::table>("curseforge")) {
        entry.provider = "curseforge";
        entry.fileId = nodeText(curseForge->get("file-id"));
        entry.projectId = nodeText(curseForge->get("project-id"));
    } else if (const auto* modrinth = update->get_as<toml::table>("modrinth")) {
        entry.provider = "modrinth";
        entry.projectId = nodeText(modrinth->get("mod-id"));
        entry.fileId = nodeText(modrinth->get("version"));
    } else {
        return core::fail("The metadata file " + file.string() + " names no mod platform.");
    }

    if (const auto* dependencies = table.get_as<toml::array>("x-prismlauncher-dependencies")) {
        for (const auto& node : *dependencies) {
            if (const auto* dependency = node.as_table()) {
                entry.dependencies.push_back({ .addonId = nodeText(dependency->get("addonId")),
                                               .type = toml_util::string(*dependency, "type"),
                                               .version = toml_util::string(*dependency, "version") });
            }
        }
    }
    return entry;
}

std::vector<Entry> readAll(const fs::path& folder)
{
    std::vector<Entry> entries;
    std::error_code error;
    for (const auto& file : fs::directory_iterator(indexDir(folder), error)) {
        if (!file.path().filename().string().ends_with(s_suffix)) {
            continue;
        }
        if (auto entry = read(file.path())) {
            entries.push_back(std::move(*entry));
        }
    }
    return entries;
}

std::optional<Entry> find(const fs::path& folder, const std::string& slug)
{
    const auto file = realPath(indexDir(folder), fileNameFor(slug));
    std::error_code error;
    if (!fs::is_regular_file(file, error)) {
        return std::nullopt;
    }
    auto entry = read(file);
    return entry ? std::optional(std::move(*entry)) : std::nullopt;
}

std::optional<Entry> findByProject(const fs::path& folder, const std::string& provider, const std::string& projectId)
{
    for (auto& entry : readAll(folder)) {
        if (entry.provider == provider && entry.projectId == projectId) {
            return std::move(entry);
        }
    }
    return std::nullopt;
}

std::string serialize(const Entry& entry)
{
    toml::table update;
    if (entry.provider == "curseforge") {
        update = toml::table{ { "file-id", toInt(entry.fileId) }, { "project-id", toInt(entry.projectId) } };
    } else {
        update = toml::table{ { "mod-id", entry.projectId }, { "version", entry.fileId } };
    }
    toml::array loaders;
    for (const auto loader : s_loaderOrder) {
        if (std::ranges::find(entry.loaders, loader) != entry.loaders.end()) {
            loaders.push_back(std::string(loader));
        }
    }
    toml::array mcVersions;
    for (const auto& version : sortedVersions(entry.mcVersions)) {
        mcVersions.push_back(version);
    }
    toml::array dependencies;
    for (const auto& dependency : entry.dependencies) {
        toml::table table{ { "addonId", dependency.addonId }, { "type", dependency.type } };
        if (!dependency.version.empty()) {
            table.emplace("version", dependency.version);
        }
        dependencies.push_back(std::move(table));
    }
    const toml::table table{
        { "name", entry.name },
        { "filename", entry.filename },
        { "side", entry.side },
        { "x-prismlauncher-loaders", std::move(loaders) },
        { "x-prismlauncher-mc-versions", std::move(mcVersions) },
        { "x-prismlauncher-release-type", entry.releaseType },
        { "x-prismlauncher-version-number", entry.versionNumber },
        { "x-prismlauncher-dependencies", std::move(dependencies) },
        { "x-prismlauncher-lock-update", entry.lockUpdate },
        { "download",
          toml::table{ { "mode", entry.mode }, { "url", entry.url }, { "hash-format", entry.hashFormat }, { "hash", entry.hash } } },
        { "update", toml::table{ { entry.provider, std::move(update) } } },
    };
    std::ostringstream out;
    out << table;
    return out.str();
}

core::Status write(const fs::path& folder, const Entry& entry)
{
    if (entry.projectId.empty() || entry.fileId.empty() || (entry.provider == "curseforge" && (toInt(entry.projectId) == 0 || toInt(entry.fileId) == 0))) {
        return core::fail("Couldn't write the metadata of " + entry.name + ": its project or file id is missing.");
    }
    const auto index = indexDir(folder);
    const auto name = fileNameFor(entry.slug);
    // a file with the same name in another letter case is the same entry; don't leave both behind
    if (const auto existing = realPath(index, name); existing.filename() != name) {
        SKINNY_TRY(core::fs::removeAll(existing));
    }
    return core::fs::writeAtomic(index / name, serialize(entry));
}

core::Status remove(const fs::path& folder, const std::string& slug)
{
    return core::fs::removeAll(realPath(indexDir(folder), fileNameFor(slug)));
}

}  // namespace content::packwiz
