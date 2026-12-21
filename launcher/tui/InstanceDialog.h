// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <vector>

#include <Tui/ZDialog.h>
#include <Tui/ZListView.h>

class MinecraftInstance;

/// Editing an instance: its mods, resource packs and shader packs, and its settings, version and deletion.
class InstanceDialog : public Tui::ZDialog {
   public:
    /// \a changed runs when the name, version or the instance itself (deleted) changed.
    InstanceDialog(Tui::ZWidget* parent, MinecraftInstance* instance, std::function<void()> changed);

   private:
    Tui::ZWidget* settingsPage();

    MinecraftInstance* m_instance;
    std::function<void()> m_changed;
    Tui::ZListView* m_pages;
    std::vector<Tui::ZWidget*> m_pageWidgets;
};
