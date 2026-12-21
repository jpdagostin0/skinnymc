// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>
#include <QList>

#include <functional>

#include <Tui/ZWidget.h>

#include "tui/TerminalImage.h"

/// A list whose rows start with a small picture (2 cells). Besides moving with the arrows it answers single keys
/// (like "i" for install) set with onKey; key names are the typed text, or "Delete" / "Space".
class IconList : public Tui::ZWidget {
   public:
    struct Item {
        QString text;
        const TerminalImage::Picture* icon = nullptr;
    };

    explicit IconList(Tui::ZWidget* parent);

    void setItems(QList<Item> items);
    int current() const { return m_current; }
    void setCurrent(int row);
    void onKey(const QString& key, std::function<void()> run) { m_keys.insert(key, std::move(run)); }

    std::function<void(int)> currentChanged;
    std::function<void(int)> activated;  // Enter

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
