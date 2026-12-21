// SPDX-License-Identifier: GPL-3.0-only
#include "tui/IconList.h"

#include <algorithm>

#include <Tui/ZEvent.h>
#include <Tui/ZSymbol.h>

#include "tui/ImageCache.h"

IconList::IconList(Tui::ZWidget* parent) : Tui::ZWidget(parent), m_layer(new KittyLayer(this))
{
    setFocusPolicy(Tui::StrongFocus);
    setSizePolicyH(Tui::SizePolicy::Expanding);
    setSizePolicyV(Tui::SizePolicy::Expanding);
    connect(ImageCache::instance(), &ImageCache::loaded, this, [this] { update(); });
}

void IconList::setItems(QList<Item> items)
{
    m_items = std::move(items);
    setCurrent(m_current);
    update();
}

void IconList::setCurrent(int row)
{
    const int old = m_current;
    m_current = std::clamp(row, 0, std::max(0, static_cast<int>(m_items.size()) - 1));
    update();
    if (old != m_current && currentChanged) {
        currentChanged(m_current);
    }
}

void IconList::paintEvent(Tui::ZPaintEvent* event)
{
    auto* painter = event->painter();
    const bool focused = focus();
    const auto fg = getColor(TUISYM_LITERAL("dataview.fg"));
    const auto bg = getColor(TUISYM_LITERAL("dataview.bg"));
    const auto selectedFg = getColor(focused ? TUISYM_LITERAL("dataview.selected.focused.fg") : TUISYM_LITERAL("dataview.selected.fg"));
    const auto selectedBg = getColor(focused ? TUISYM_LITERAL("dataview.selected.focused.bg") : TUISYM_LITERAL("dataview.selected.bg"));
    painter->clear(fg, bg);
    m_layer->clear();

    const int rows = std::max(1, geometry().height());
    m_top = std::clamp(m_top, std::max(0, m_current - rows + 1), m_current);
    const int width = geometry().width();
    for (int row = 0; row < rows && m_top + row < m_items.size(); ++row) {
        const auto& item = m_items[m_top + row];
        const bool selected = m_top + row == m_current;
        if (selected) {
            painter->clearRect(0, row, width, 1, selectedFg, selectedBg);
        }
        painter->writeWithColors(3, row, item.text, selected ? selectedFg : fg, selected ? selectedBg : bg);
        if (item.icon && TerminalImage::enabled()) {
            if (TerminalImage::kitty()) {
                m_layer->add(item.icon, QRect(0, row, 2, 1));
            } else {
                TerminalImage::paintBlocks(painter, item.icon->image, QRect(0, row, 2, 1));
            }
        }
    }
}

void IconList::keyEvent(Tui::ZKeyEvent* event)
{
    const int page = std::max(1, geometry().height() - 1);
    QString name = event->text();
    if (event->key() == Tui::Key_Delete) {
        name = "Delete";
    } else if (name == " ") {
        name = "Space";
    }
    const bool plain = event->modifiers() == 0 || event->modifiers() == Tui::ShiftModifier;
    if (const auto it = m_keys.constFind(name); plain && it != m_keys.cend()) {
        (*it)();
        return;
    }
    switch (event->key()) {
        case Tui::Key_Up: setCurrent(m_current - 1); break;
        case Tui::Key_Down: setCurrent(m_current + 1); break;
        case Tui::Key_PageUp: setCurrent(m_current - page); break;
        case Tui::Key_PageDown: setCurrent(m_current + page); break;
        case Tui::Key_Home: setCurrent(0); break;
        case Tui::Key_End: setCurrent(static_cast<int>(m_items.size()) - 1); break;
        case Tui::Key_Enter:
            if (activated && !m_items.isEmpty()) {
                activated(m_current);
            }
            break;
        default: Tui::ZWidget::keyEvent(event);
    }
}
