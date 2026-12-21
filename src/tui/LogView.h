// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>
#include <string>

#include <ftxui/component/component.hpp>

#include "tui/GameRuns.h"

namespace tui {

/// The log of a running (or finished) game, coloured by level. Follows the end until scrolled up; End follows
/// again. k kills the game, Esc goes back.
ftxui::Component logView(const std::string& instanceId, const std::string& title, std::shared_ptr<GameRun> run);

}  // namespace tui
