// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the tui/cli workstream
#include "cli/Cli.h"

#include <cstdio>

namespace cli {

int launch(const std::string&, const game::LaunchOptions&)
{
    std::fputs("Not implemented yet.\n", stderr);
    return 1;
}

int importAll(const std::vector<std::string>&)
{
    std::fputs("Not implemented yet.\n", stderr);
    return 1;
}

}  // namespace cli
