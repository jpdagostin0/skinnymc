// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <vector>

#include "game/Launch.h"

namespace cli {

/// --launch: launches the instance and prints progress and the game log to the terminal (coloured by level when
/// stdout is a terminal) until the game exits; Ctrl-C stops the game. Returns the process exit code: 0 when the
/// game ran and exited normally, 1 otherwise.
int launch(const std::string& instanceId, const game::LaunchOptions& options);

/// --import / positional URLs: imports each source in order, printing progress. 0 if all succeeded.
int importAll(const std::vector<std::string>& sources);

}  // namespace cli
