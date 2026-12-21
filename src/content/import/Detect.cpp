// SPDX-License-Identifier: GPL-3.0-only
#include "content/import/Detect.h"

namespace content::imports {

core::Result<Detected> detect(const std::vector<core::zip::Entry>& entries)
{
    for (const auto& entry : entries) {
        if (entry.name == "modrinth.index.json") {
            return Detected{ PackType::Modrinth, {} };
        }
        if (entry.name == "manifest.json") {
            return Detected{ PackType::CurseForge, {} };
        }
        const auto slash = entry.name.rfind('/');
        const auto fileName = slash == std::string::npos ? entry.name : entry.name.substr(slash + 1);
        if (fileName == "instance.cfg") {
            auto root = slash == std::string::npos ? std::string() : entry.name.substr(0, slash + 1);
            if (root.starts_with("./")) {
                root.erase(0, 2);
            }
            return Detected{ PackType::Prism, root };
        }
    }
    return core::fail("The archive isn't a modpack SkinnyMC knows (Modrinth, CurseForge or a Prism/MultiMC instance).");
}

}  // namespace content::imports
