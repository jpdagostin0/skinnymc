// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>
#include <QList>

#include <functional>

#include <Tui/ZWidget.h>

#include "tui/TerminalImage.h"

/// A list whose entries start with a picture (6 x 3 cells, about square), with a bold title and a detail line. Besides moving with the arrows it answers single keys
/// (like "i" for install) set with onKey; key names are the typed text, or "Delete" / "Space".
class IconList : public Tui::ZWidget {
   public:
    struct Item {
        QString text;
        const TerminalImage::Picture* icon = nullptr;
        QString detail = {};
    };

    explicit IconList(Tui::ZWidget* parent);

    void setItems(QList<Item> items);
    int current() const { return m_current; }
    void setCurrent(int row);
    void onKey(const QString& key, std::function<void()> run) { m_keys.insert(key, std::move(run)); }

    static constexpr int s_rowHeight = 3;
    static constexpr int s_iconColumns = 6;

    std::function<void(int)> currentChanged;
    std::function<void(int)> activated;  // Enter

    /// As wide as its minimum width, as tall as all entries.
    QSize sizeHint() const override { return { minimumSize().width(), static_cast<int>(m_items.size()) * s_rowHeight }; }

   protected:
    void paintEvent(Tui::ZPaintEvent* event) override;
    void keyEvent(Tui::ZKeyEvent* event) override;

   private:
    QList<Item> m_items;
    int m_current = 0;
    int m_top = 0;
    QHash<QString, std::function<void()>> m_keys;
    KittyLayer* m_layer;
};
