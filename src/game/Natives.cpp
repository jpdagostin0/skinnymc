// SPDX-License-Identifier: GPL-3.0-only
#include "game/Natives.h"

#include "core/Fs.h"
#include "core/Zip.h"

namespace game {

core::Status extractNatives(const std::vector<meta::Library>& natives, const std::filesystem::path& target, int javaMajor)
{
    // natives are per launch: leftovers of another version must not be loaded
    SKINNY_TRY(core::fs::removeAll(target));
    SKINNY_TRY(core::fs::ensureDir(target));
    const bool jniHack = javaMajor >= 8;
    for (const auto& library : natives) {
        auto status = core::zip::extract(library.path, target, [&library, jniHack](const std::string& entry) -> std::string {
            for (const auto& prefix : library.extractExclude) {
                if (entry.starts_with(prefix)) {
                    return {};
                }
            }
            static constexpr std::string_view jnilib = ".jnilib";
            if (jniHack && entry.ends_with(jnilib)) {
                return entry.substr(0, entry.size() - jnilib.size()) + ".dylib";
            }
            return entry;
        });
        if (!status) {
            return core::fail("Couldn't extract the natives " + library.path.string() + " to " + target.string() + ": " + status.error());
        }
    }
    return {};
}

}  // namespace game
