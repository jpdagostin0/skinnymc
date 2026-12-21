// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Widgets.h"

#include <algorithm>

namespace tui {

using namespace ftxui;

Element footer(const KeyHints& keys, const std::string& message)
{
    Elements parts;
    if (!message.empty()) {
        parts.push_back(text(" " + message) | bold);
        parts.push_back(text(" │"));
    }
    for (std::size_t i = 0; i < keys.size(); ++i) {
        parts.push_back(text(i == 0 ? " " : " · "));
        parts.push_back(text(keys[i].first) | bold | color(Color::BlueLight));
        parts.push_back(text(" " + keys[i].second));
    }
    return hbox(std::move(parts));
}

Element header(const std::string& title, const std::string& right)
{
    return hbox({ text(" " + title + " ") | bold, filler(), text(right + " ") | dim });
}

Decorator highlight(bool selected, bool focused)
{
    if (!selected) {
        return nothing;
    }
    if (focused) {
        return [](Element e) { return std::move(e) | bgcolor(Color::Blue) | color(Color::White); };
    }
    return bgcolor(Color::GrayDark);
}

Decorator levelStyle(core::Level level)
{
    switch (level) {
        case core::Level::Debug: return dim;
        case core::Level::Warning: return color(Color::Yellow);
        case core::Level::Error: return color(Color::Red);
        case core::Level::Fatal: return [](Element e) { return std::move(e) | color(Color::Red) | bold; };
        case core::Level::Launcher: return color(Color::Cyan);
        case core::Level::Info: break;
    }
    return nothing;
}

bool isKey(const Event& event, std::string_view key)
{
    return event.is_character() && event.character() == key;
}

bool moveCursor(const Event& event, int& current, int count, int page)
{
    if (event == Event::ArrowUp) {
        --current;
    } else if (event == Event::ArrowDown) {
        ++current;
    } else if (event == Event::PageUp) {
        current -= std::max(1, page);
    } else if (event == Event::PageDown) {
        current += std::max(1, page);
    } else if (event == Event::Home) {
        current = 0;
    } else if (event == Event::End) {
        current = count - 1;
    } else {
        return false;
    }
    current = std::clamp(current, 0, std::max(0, count - 1));
    return true;
}

}  // namespace tui
