// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <vector>

#include <ftxui/component/component.hpp>

#include "tui/View.h"
#include "tui/IconList.h"

namespace tui {

/// What the main screen shows of an instance.
struct InstanceRow {
    std::string id;
    std::string name;
    std::string detail;  ///< "1.21.4, Fabric 0.16.9"
    std::string minecraftVersion;
    std::string group;
    std::string lastLaunch;  ///< "2026-12-20 14:03", "never"
};

/// The main screen: instances on the left, the selected one's details and log on the right, keys in the footer.
class MainView : public View {
   public:
    MainView();

    /// Reloads the instances and the active account on a worker.
    void reload();
    void setRows(std::vector<InstanceRow> rows);
    void setAccount(std::string account) { m_account = std::move(account); }
    void setMessage(std::string message) { m_message = std::move(message); }

    ftxui::Element OnRender() override;
    bool OnEvent(ftxui::Event event) override;
    bool Focusable() const override { return true; }

   private:
    const InstanceRow* selected() const;
    void launch();
    void openMenu();
    void nextAccount();
    void addAccount();
    void rename();
    void copy();
    void remove();
    void import();

    std::vector<InstanceRow> m_rows;
    IconList m_list;
    std::string m_account;
    std::string m_message;
};

}  // namespace tui
