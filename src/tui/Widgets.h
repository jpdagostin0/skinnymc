// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <utility>
#include <vector>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include "core/Log.h"

namespace tui {

/// Key hints: {"Enter", "launch"}, {"n", "new"} ... drawn as "Enter launch · n new".
using KeyHints = std::vector<std::pair<std::string, std::string>>;
ftxui::Element footer(const KeyHints& keys, const std::string& message = {});

/// The title line of a view.
ftxui::Element header(const std::string& title, const std::string& right = {});

/// The selection highlight (focused: blue, else grey), over the terminal's own colours otherwise.
ftxui::Decorator highlight(bool selected, bool focused);

/// Text colour of a log line of \a level.
ftxui::Decorator levelStyle(core::Level level);

/// Whether \a event is the plain character \a key.
bool isKey(const ftxui::Event& event, std::string_view key);

/// Moves a list cursor for the usual keys (arrows, Page Up/Down, Home, End); \a page is the visible count.
/// True if \a event was one of them.
bool moveCursor(const ftxui::Event& event, int& current, int count, int page);

}  // namespace tui
