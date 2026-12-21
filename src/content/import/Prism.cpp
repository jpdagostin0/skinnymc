// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>

#include "content/import/Planners.h"
#include "core/Ini.h"
#include "core/Zip.h"

namespace content::imports {

core::Result<Plan> planPrism(const std::filesystem::path& archive, const std::string& root)
{
    auto cfgText = core::zip::read(archive, root + "instance.cfg");
    if (!cfgText) {
        return core::fail(std::move(cfgText).error());
    }
    const auto cfg = core::Ini::parse(*cfgText);

    Plan plan;
    plan.type = PackType::Prism;
    plan.root = root;
    plan.name = cfg.get("name", "");
    if (plan.name.empty()) {
        // instance.cfg without a name: the folder it came in, else the archive's name
        plan.name = root.empty() ? archive.stem().string() : std::filesystem::path(root).parent_path().filename().string();
    }

    const auto type = cfg.get("InstanceType", "OneSix");
    if (type != "OneSix") {
        return core::fail("\"" + plan.name + "\" is a " + type + " instance; SkinnyMC (like Prism Launcher) only runs OneSix instances.");
    }
    auto entries = core::zip::list(archive);
    if (!entries) {
        return core::fail(std::move(entries).error());
    }
    const auto hasPack = std::ranges::any_of(*entries, [&](const core::zip::Entry& e) { return e.name == root + "mmc-pack.json"; });
    if (!hasPack) {
        // instances from before mmc-pack.json kept their versions in instance.cfg (MultiMC's pre-component config)
        const auto minecraft = cfg.get("IntendedVersion", "");
        if (minecraft.empty()) {
            return core::fail("\"" + plan.name + "\" has neither an mmc-pack.json nor a Minecraft version in its instance.cfg.");
        }
        plan.components.emplace_back("net.minecraft", minecraft);
        if (const auto lwjgl = cfg.get("LWJGLVersion", ""); !lwjgl.empty()) {
            plan.components.emplace_back("org.lwjgl", lwjgl);
        }
        if (const auto forge = cfg.get("ForgeVersion", ""); !forge.empty()) {
            plan.components.emplace_back("net.minecraftforge", forge);
        }
        if (const auto liteloader = cfg.get("LiteloaderVersion", ""); !liteloader.empty()) {
            plan.components.emplace_back("com.mumfrey.liteloader", liteloader);
        }
    }
    return plan;
}

}  // namespace content::imports
