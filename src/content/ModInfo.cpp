// SPDX-License-Identifier: GPL-3.0-only
#include "content/ModInfo.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <sstream>

#include "content/Toml.h"
#include "core/Ini.h"
#include "core/Json.h"

namespace content::modinfo {

namespace {

core::Json parseLenient(std::string_view text)
{
    auto json = core::Json::parse(text, nullptr, false);
    return json.is_discarded() ? core::Json() : json;
}

std::string str(const core::Json& object, const char* key, std::string fallback = {})
{
    return core::value<std::string>(object, key, std::move(fallback));
}

bool startsWith(std::string_view text, std::string_view prefix)
{
    return text.substr(0, prefix.size()) == prefix;
}

int leadingNumber(std::string_view text)
{
    int number = 0;
    std::from_chars(text.data(), text.data() + text.size(), number);
    return number;
}

/// fabric/quilt "icon": a path, or a map of sizes ("64" or "64x64") to paths; the largest wins.
std::string bestIcon(const core::Json& icon)
{
    if (icon.is_string()) {
        return icon.get<std::string>();
    }
    if (!icon.is_object() || icon.empty()) {
        return {};
    }
    int largest = 0;
    std::string best;
    for (const auto& [key, value] : icon.items()) {
        const auto size = leadingNumber(key.substr(0, key.find('x')));
        if (size > largest && value.is_string()) {
            largest = size;
            best = value.get<std::string>();
        }
    }
    if (best.empty() && icon.begin()->is_string()) {
        best = icon.begin()->get<std::string>();
    }
    return best;
}

}  // namespace

Details readFabric(std::string_view json)
{
    const auto object = parseLenient(json);
    Details details;
    details.modId = str(object, "id");
    details.version = str(object, "version");
    details.name = str(object, "name", details.modId);
    details.description = str(object, "description");
    if (core::value<int>(object, "schemaVersion", 0) < 1) {
        return details;
    }
    if (const auto it = object.find("authors"); it != object.end() && it->is_array()) {
        for (const auto& author : *it) {
            details.authors.push_back(author.is_object() ? str(author, "name") : author.is_string() ? author.get<std::string>() : "");
        }
    }
    if (const auto it = object.find("icon"); it != object.end()) {
        details.iconFile = bestIcon(*it);
    }
    if (const auto it = object.find("depends"); it != object.end() && it->is_object()) {
        for (const auto& [key, value] : it->items()) {
            if (key != "fabricloader" && key != "minecraft" && !startsWith(key, "fabric-")) {
                details.dependencies.push_back(key);
            }
        }
    }
    return details;
}

Details readQuilt(std::string_view json)
{
    const auto object = parseLenient(json);
    Details details;
    if (core::value<int>(object, "schema_version", 0) != 1) {
        return details;
    }
    const auto loader = core::value<core::Json>(object, "quilt_loader");
    details.modId = str(loader, "id");
    details.version = str(loader, "version");
    const auto metadata = core::value<core::Json>(loader, "metadata");
    details.name = str(metadata, "name", details.modId);
    details.description = str(metadata, "description");
    if (const auto contributors = core::value<core::Json>(metadata, "contributors"); contributors.is_object()) {
        for (const auto& [name, role] : contributors.items()) {
            details.authors.push_back(name);
        }
    }
    if (metadata.is_object()) {
        if (const auto it = metadata.find("icon"); it != metadata.end()) {
            details.iconFile = bestIcon(*it);
        }
    }
    if (const auto depends = core::value<core::Json>(object, "depends"); depends.is_array()) {
        for (const auto& dependency : depends) {
            std::string id;
            if (dependency.is_string()) {
                id = dependency.get<std::string>();
            } else if (dependency.is_object()) {
                if (core::value<bool>(dependency, "optional", false)) {
                    continue;
                }
                id = str(dependency, "id");
            } else {
                continue;
            }
            if (id != "minecraft" && !startsWith(id, "quilt_")) {
                details.dependencies.push_back(id);
            }
        }
    }
    return details;
}

Details readModsToml(std::string_view text)
{
    Details details;
    const auto parsed = toml_util::parse(text);
    if (!parsed) {
        return details;
    }
    const auto& root = *parsed;
    const auto* mods = root.get_as<toml::array>("mods");
    const auto* mod = mods && !mods->empty() ? mods->get_as<toml::table>(0) : nullptr;
    if (!mod) {
        return details;
    }
    details.modId = toml_util::string(*mod, "modId");
    details.version = toml_util::string(*mod, "version");
    details.name = toml_util::string(*mod, "displayName");
    details.description = toml_util::string(*mod, "description");

    // optional properties may sit at the root or in [[mods]]
    const auto either = [&](std::string_view key) { return toml_util::string(root, key, toml_util::string(*mod, key)); };
    if (auto authors = either("authors"); !authors.empty()) {
        details.authors.push_back(std::move(authors));
    }
    details.iconFile = either("iconFile");
    if (details.iconFile.empty()) {
        details.iconFile = either("logoFile");
    }

    const auto addDependencies = [&details](const toml::array* dependencies) {
        static constexpr std::array<std::string_view, 4> s_ignored = { "", "forge", "neoforge", "minecraft" };
        if (!dependencies) {
            return;
        }
        for (const auto& node : *dependencies) {
            const auto* dependency = node.as_table();
            if (!dependency) {
                continue;
            }
            const auto* modId = dependency->get_as<std::string>("modId");
            if (!modId || std::ranges::find(s_ignored, modId->get()) != s_ignored.end()) {
                continue;
            }
            const auto* type = dependency->get_as<std::string>("type");
            const auto* mandatory = dependency->get_as<bool>("mandatory");
            if ((type && type->get() == "required") || (mandatory && mandatory->get())) {
                details.dependencies.push_back(modId->get());
            }
        }
    };
    if (const auto* dependencies = root.get("dependencies")) {
        if (const auto* array = dependencies->as_array()) {
            addDependencies(array);
        } else if (const auto* table = dependencies->as_table()) {
            std::string key = details.modId;
            if (!table->contains(key) && !table->empty()) {
                key = std::string(table->begin()->first.str());
            }
            addDependencies(table->get_as<toml::array>(key));
        }
    }
    return details;
}

Details readMcModInfo(std::string_view json)
{
    const auto document = parseLenient(json);
    core::Json list;
    if (document.is_array()) {
        list = document;
    } else if (document.is_object()) {
        list = document.contains("modlist") ? document["modlist"] : core::value<core::Json>(document, "modList");
    }
    if (!list.is_array() || list.empty() || !list[0].is_object()) {
        return {};
    }
    const auto& first = list[0];
    Details details;
    details.modId = str(first, "modid");
    // authors who copied the example mod without renaming it
    if (auto name = str(first, "name"); name != "Example Mod") {
        details.name = std::move(name);
    }
    details.version = str(first, "version");
    details.description = str(first, "description");
    auto authors = core::value<core::Json>(first, "authorList");
    if (!authors.is_array() || authors.empty()) {
        authors = core::value<core::Json>(first, "authors");
    }
    if (authors.is_array()) {
        for (const auto& author : authors) {
            details.authors.push_back(author.is_string() ? author.get<std::string>() : "");
        }
    }
    details.iconFile = str(first, "logoFile");
    if (startsWith(details.modId, "mod_")) {
        details.modId.erase(0, 4);
    }
    auto dependencies = core::value<core::Json>(first, "requiredMods");
    if (!first.contains("requiredMods")) {
        dependencies = core::value<core::Json>(first, "dependencies");
    }
    if (dependencies.is_array()) {
        for (const auto& value : dependencies) {
            auto dependency = value.is_string() ? value.get<std::string>() : std::string();
            if (dependency == "mod_MinecraftForge" || dependency == "Forge") {
                continue;
            }
            if (const auto colon = dependency.find(':'); colon != std::string::npos) {
                dependency.erase(0, colon + 1);
            }
            if (const auto at = dependency.find('@'); at != std::string::npos) {
                dependency.erase(at);
            }
            if (startsWith(dependency, "mod_")) {
                dependency.erase(0, 4);
            }
            details.dependencies.push_back(dependency);
        }
    }
    return details;
}

Details readLiteMod(std::string_view json)
{
    const auto object = parseLenient(json);
    Details details;
    details.modId = details.name = str(object, "name");
    details.version = object.is_object() && object.contains("version") ? str(object, "version") : str(object, "revision");
    if (auto author = str(object, "author"); !author.empty()) {
        details.authors.push_back(std::move(author));
    }
    details.description = str(object, "description");
    return details;
}

Details readForgeVersion(std::string_view properties)
{
    Details details;
    details.name = "Minecraft Forge";
    details.modId = "Forge";
    const auto ini = core::Ini::parse(std::string(properties));
    details.version = ini.get("forge.major.number", "0") + "." + ini.get("forge.minor.number", "0") + "." +
                      ini.get("forge.revision.number", "0") + "." + ini.get("forge.build.number", "0");
    return details;
}

std::string manifestVersion(std::string_view manifest)
{
    static constexpr std::string_view s_key = "implementation-version: ";
    std::istringstream lines{ std::string(manifest) };
    std::string line;
    std::string version;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::string lower = line.substr(0, s_key.size());
        std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == s_key) {
            version = line.substr(s_key.size());
            break;
        }
    }
    // build scripts that use ${projectversion} leave this unexpanded
    if (version.empty() || version.find("task ':jar' property 'archiveVersion'") != std::string::npos) {
        return "NONE";
    }
    return version;
}

}  // namespace content::modinfo
