// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace content::modinfo {

/// What a mod's own metadata file says about it (Prism's ModDetails, the parts this program uses).
struct Details {
    std::string modId;
    std::string name;
    std::string version;
    std::string description;
    std::vector<std::string> authors;
    std::string iconFile;  ///< path inside the jar
    std::vector<std::string> dependencies;
};

Details readFabric(std::string_view json);     ///< fabric.mod.json
Details readQuilt(std::string_view json);      ///< quilt.mod.json
Details readModsToml(std::string_view toml);   ///< META-INF/mods.toml and META-INF/neoforge.mods.toml
Details readMcModInfo(std::string_view json);  ///< mcmod.info, both the old array and the modList formats
Details readLiteMod(std::string_view json);    ///< litemod.json
Details readForgeVersion(std::string_view properties);  ///< forgeversion.properties (Forge itself as a jar mod)
/// Implementation-Version from META-INF/MANIFEST.MF, "NONE" when missing or unexpanded (as Forge does).
std::string manifestVersion(std::string_view manifest);

}  // namespace content::modinfo
