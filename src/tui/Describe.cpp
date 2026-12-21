// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Describe.h"

#include "meta/Meta.h"

namespace tui {

std::string loaderName(const std::string& uid)
{
    for (const auto& loader : meta::loaders()) {
        if (loader.uid == uid) {
            return loader.name;
        }
    }
    return meta::displayName(uid);
}

std::string versionLine(const meta::PackProfile& profile)
{
    std::string line = profile.minecraftVersion();
    for (const auto& loader : meta::loaders()) {
        if (const auto version = profile.version(loader.uid); !version.empty()) {
            line += (line.empty() ? "" : ", ") + loader.name + " " + version;
        }
    }
    return line;
}

}  // namespace tui
