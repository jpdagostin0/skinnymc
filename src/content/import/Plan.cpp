// SPDX-License-Identifier: GPL-3.0-only
#include "content/import/Plan.h"

namespace content::imports {

bool staysInside(const std::string& path)
{
    if (path.empty()) {
        return false;
    }
    const std::filesystem::path p(path);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        return false;
    }
    const auto normal = p.lexically_normal();
    if (normal.empty() || normal == ".") {
        return false;
    }
    return *normal.begin() != "..";
}

}  // namespace content::imports
