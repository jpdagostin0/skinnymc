// SPDX-License-Identifier: GPL-3.0-only
#include "tui/IconList.h"

#include <algorithm>

#include "tui/Kitty.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

void IconList::setItems(std::vector<IconItem> items)
{
    m_items = std::move(items);
    setCurrent(m_current);
}

void IconList::setCurrent(int index)
{
    m_current = std::clamp(index, 0, std::max(0, static_cast<int>(m_items.size()) - 1));
}

int IconList::visibleCount() const
{
    const int height = m_box.y_max - m_box.y_min + 1;
    // before the first frame the size isn't known yet
    return height > 0 ? std::max(1, height / s_rowHeight) : 8;
}

bool IconList::handle(const Event& event)
{
    return moveCursor(event, m_current, static_cast<int>(m_items.size()), visibleCount());
}

namespace {
/// One terminal line: FTXUI's text() breaks at newlines, which would push the entry into the next one's rows.
std::string oneLine(std::string s)
{
    std::ranges::replace_if(s, [](char c) { return c == '\n' || c == '\r' || c == '\t'; }, ' ');
    return s;
}
}  // namespace

Element IconList::render(bool focused, const std::string& emptyText)
{
    if (m_items.empty()) {
        return text(" " + emptyText) | dim | yflex | reflect(m_box);
    }
    const int visible = visibleCount();
    m_top = std::clamp(m_top, std::max(0, m_current - visible + 1), m_current);
    Elements rows;
    for (int i = m_top; i < static_cast<int>(m_items.size()) && i < m_top + visible; ++i) {
        const auto& item = m_items[static_cast<std::size_t>(i)];
        const bool selected = i == m_current;
        std::string name = item.text;
        if (item.checked) {
            name = (*item.checked ? "[x] " : "[ ] ") + name;
        }
        auto words = vbox({ text(oneLine(name)) | bold, text(oneLine(item.detail)) | (selected ? nothing : color(Color::GrayLight)), text("") }) | xflex |
                     highlight(selected, focused);
        // asking for a picture starts loading it, so only when they are shown
        const Picture* picture = item.icon && imagesEnabled() ? item.icon() : nullptr;
        rows.push_back(hbox({ pictureView(picture, s_iconColumns, s_rowHeight), text(" ") | highlight(selected, focused), words }));
    }
    rows.push_back(filler());
    return vbox(std::move(rows)) | yflex | reflect(m_box);
}

}  // namespace tui
