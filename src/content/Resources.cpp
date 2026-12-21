// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the content workstream
#include "content/Resources.h"

namespace content {

std::filesystem::path folder(const instances::Instance& instance, Kind kind)
{
    switch (kind) {
        case Kind::ResourcePack: return instance.gameDir() / "resourcepacks";
        case Kind::ShaderPack: return instance.gameDir() / "shaderpacks";
        default: return instance.gameDir() / "mods";
    }
}
core::Result<std::vector<LocalResource>> scan(const instances::Instance&, Kind) { return core::fail("Not implemented yet."); }
core::Status setEnabled(LocalResource&, bool) { return core::fail("Not implemented yet."); }
core::Status remove(const instances::Instance&, const LocalResource&) { return core::fail("Not implemented yet."); }
core::Result<std::string> iconData(const LocalResource&) { return core::fail("Not implemented yet."); }

}  // namespace content
