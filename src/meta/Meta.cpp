// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the meta workstream
#include "meta/Meta.h"

namespace meta {

core::Result<std::vector<Package>> packages(core::Job&) { return core::fail("Not implemented yet."); }
core::Result<std::vector<VersionEntry>> versions(const std::string&, core::Job&) { return core::fail("Not implemented yet."); }
core::Result<core::Json> versionFile(const std::string&, const std::string&, core::Job&) { return core::fail("Not implemented yet."); }
std::string displayName(const std::string& uid) { return uid; }
const std::vector<Loader>& loaders()
{
    static const std::vector<Loader> s_loaders = {
        { "net.neoforged", "NeoForge", "neoforge" },
        { "net.minecraftforge", "Forge", "forge" },
        { "net.fabricmc.fabric-loader", "Fabric", "fabric" },
        { "org.quiltmc.quilt-loader", "Quilt", "quilt" },
        { "com.mumfrey.liteloader", "LiteLoader", "liteloader" },
    };
    return s_loaders;
}
core::Result<std::string> pickLoaderVersion(const std::string&, const std::string&, core::Job&) { return core::fail("Not implemented yet."); }

}  // namespace meta
