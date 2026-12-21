// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <ftxui/component/component.hpp>

namespace tui {

/// Asks for a line of text; Enter calls \a accepted (after closing the dialog), Esc cancels. \a secret hides
/// what is typed (passwords).
ftxui::Component promptView(const std::string& title, const std::string& label, const std::string& initial,
                            std::function<void(const std::string&)> accepted, bool secret = false);

/// Asks a yes/no question; y/Enter confirms, n/Esc cancels.
ftxui::Component confirmView(const std::string& title, const std::string& question, std::function<void()> confirmed);

/// A message with Enter/Esc to close.
ftxui::Component messageView(const std::string& title, const std::string& message);

/// A list of choices (Enter picks one, Esc cancels). Each choice may name a key that picks it directly.
struct Choice {
    std::string label;
    std::string key;
    std::function<void()> action;
};
ftxui::Component menuView(const std::string& title, std::vector<Choice> choices);

}  // namespace tui
