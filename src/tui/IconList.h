// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "tui/Image.h"

namespace tui {

/// One entry: a 6x3-cell picture, the name in bold and a grey detail line beside it, optionally "[x]".
struct IconItem {
    std::function<const Picture*()> icon;  ///< asked on every frame (pictures arrive later); may be empty
    std::string text;
    std::string detail;
    std::optional<bool> checked;
};

/// A list of IconItems, three rows each, that keeps the current entry visible.
class IconList {
   public:
    static constexpr int s_iconColumns = 6;
    static constexpr int s_rowHeight = 3;

    void setItems(std::vector<IconItem> items);
    const std::vector<IconItem>& items() const { return m_items; }
    std::vector<IconItem>& items() { return m_items; }
    int current() const { return m_current; }
    void setCurrent(int index);
    bool empty() const { return m_items.empty(); }

    /// Moves the cursor for arrow/page keys; true if \a event was one.
    bool handle(const ftxui::Event& event);
    ftxui::Element render(bool focused, const std::string& emptyText);

   private:
    int visibleCount() const;
    std::vector<IconItem> m_items;
    int m_current = 0;
    int m_top = 0;
    ftxui::Box m_box;
};

}  // namespace tui
