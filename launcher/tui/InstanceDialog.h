// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>

#include <Tui/ZDialog.h>
#include <Tui/ZTextLine.h>

class MinecraftInstance;

/// Editing an instance: its mods, resource packs and shader packs, and its settings, version and deletion.
class InstanceDialog : public Tui::ZDialog {
   public:
    /// \a changed runs when the name, version or the instance itself (deleted) changed.
    InstanceDialog(Tui::ZWidget* parent, MinecraftInstance* instance, std::function<void()> changed);

   protected:
    void keyEvent(Tui::ZKeyEvent* event) override;

   private:
    Tui::ZWidget* settingsPage();
    void showTab(int tab);

    MinecraftInstance* m_instance;
    std::function<void()> m_changed;
    Tui::ZTextLine* m_tabBar;
    Tui::ZTextLine* m_hint;
    Tui::ZWidget* m_resources;
    Tui::ZWidget* m_settings;
    int m_tab = 0;
};
