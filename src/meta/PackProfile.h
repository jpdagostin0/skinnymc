// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Json.h"
#include "core/Result.h"
#include "meta/LaunchProfile.h"
#include "meta/Meta.h"

namespace meta {

/// One entry of mmc-pack.json.
struct Component {
    std::string uid;
    std::string version;
    std::string cachedName;
    std::string cachedVersion;
    std::vector<Require> cachedRequires;
    bool important = false;
    bool dependencyOnly = false;
    bool disabled = false;
    core::Json extra = core::Json::object();  ///< members this program doesn't know, written back unchanged
};

/// An instance's mmc-pack.json (formatVersion 1) plus its custom patches (<instance>/patches/<uid>.json, which
/// replace the meta file of that uid).
class PackProfile {
   public:
    static core::Result<PackProfile> load(const std::filesystem::path& instanceDir);  ///< missing file = empty
    core::Status save() const;

    const std::vector<Component>& components() const { return m_components; }
    std::string version(const std::string& uid) const;  ///< "" if the component isn't there
    std::string minecraftVersion() const { return version("net.minecraft"); }
    /// Platform names ("fabric", "forge", ...) of the mod loaders present (Quilt also counts as "fabric"-compatible
    /// for searching: it returns {"quilt", "fabric"}).
    std::vector<std::string> loaders() const;

    /// Adds the component (Minecraft first, then the rest in Prism's order) or changes its version. A non-empty
    /// version marks it important=false/dependencyOnly=false (a user choice). Call resolve() afterwards.
    void setComponent(const std::string& uid, const std::string& version);
    void removeComponent(const std::string& uid);

    /// Prism's ComponentUpdateTask: loads the meta file of every component, adds the components they require
    /// (dependencyOnly, at the "equals"/"suggests" version), updates dependencyOnly ones to what is required,
    /// removes dependencyOnly ones nothing requires, fails on conflicts or unmet "equals" requirements with a
    /// readable message, fills the cached* fields and saves.
    core::Status resolve(core::Job& job);

    /// Merges the components' version files into what is needed to launch (Prism's LaunchProfile /
    /// OneSixVersionFormat): rules for this OS/arch, "+libraries", "+tweakers", "+traits", "+jvmArgs",
    /// "+agents", "mavenFiles", "mainJar", "assetIndex", "compatibleJavaMajors", jar mods. Call after resolve().
    core::Result<LaunchProfile> launchProfile(core::Job& job) const;

   private:
    std::filesystem::path m_dir;
    std::vector<Component> m_components;
    core::Json m_extra = core::Json::object();
};

}  // namespace meta
