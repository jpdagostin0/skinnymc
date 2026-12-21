// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string_view>

namespace core {

/// Severity of a log line; the game's log levels map onto these (see game/Launch.h).
enum class Level { Debug, Info, Warning, Error, Fatal, Launcher };

std::string_view levelName(Level level);

}  // namespace core
