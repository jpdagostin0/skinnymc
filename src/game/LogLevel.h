// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>

#include "core/Log.h"

namespace game {

/// Splits the level off a line of game output like Prism's LaunchTask/LogParser: a "!![LEVEL]!" prefix (removed
/// from \a line), else the "[time] [thread/LEVEL]:" log4j pattern, old Forge "[INFO]"-style tags, exceptions;
/// indented lines (stack traces) keep \a previous; anything else is Error on stderr and Info on stdout.
core::Level classifyLine(std::string& line, bool fromStderr, core::Level previous);

/// A level name as Prism's MessageLevel knows it ("WARN", "info", "STDERR", ...); Info for unknown names.
core::Level levelFromName(std::string name);

}  // namespace game
