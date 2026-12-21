// SPDX-License-Identifier: GPL-3.0-only
#include "content/Remote.h"

#include <algorithm>

namespace content::remote {

std::vector<std::string> loaderFilter(Kind kind, const std::vector<std::string>& loaders)
{
    return kind == Kind::Mod || kind == Kind::Modpack ? loaders : std::vector<std::string>{};
}

void sortNewestFirst(std::vector<File>& files)
{
    std::ranges::stable_sort(files, [](const File& a, const File& b) { return a.version.date > b.version.date; });
}

}  // namespace content::remote
