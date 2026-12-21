// SPDX-License-Identifier: GPL-3.0-only
#include <vector>

#include "game/Accounts.h"
#include "tui/App.h"
#include "tui/Dialogs.h"
#include "tui/Views.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

class AccountsView : public ComponentBase {
   public:
    explicit AccountsView(std::function<void()> changed) : m_changed(std::move(changed)) { load(); }

    Element OnRender() override
    {
        Elements rows;
        for (std::size_t i = 0; i < m_accounts.size(); ++i) {
            const auto& account = m_accounts[i];
            rows.push_back(hbox({ text(account.active ? " ● " : "   "), text(account.name) | bold, text("  " + account.uuid) | dim, filler() }) |
                           highlight(static_cast<int>(i) == m_current, true));
        }
        if (rows.empty()) {
            rows.push_back(text(" No accounts yet. Press a to add an offline account.") | dim);
        }
        return vbox({ header("Accounts", "offline only"), separator(), vbox(std::move(rows)) | flex, separator(),
                      footer({ { "Enter", "use" }, { "a", "add" }, { "Del", "remove" }, { "Esc", "back" } }, m_message) });
    }

    bool OnEvent(Event event) override
    {
        if (moveCursor(event, m_current, static_cast<int>(m_accounts.size()), 10)) {
            return true;
        }
        const bool any = m_current < static_cast<int>(m_accounts.size());
        if (event == Event::Escape || isKey(event, "q")) {
            App::get().pop();
            m_changed();
        } else if (isKey(event, "a") || isKey(event, "o")) {
            App::get().push(promptView("Add an offline account", "Player name:", "", [this](const std::string& name) {
                if (auto account = game::accounts::add(name); !account) {
                    m_message = account.error();
                }
                load();
            }));
        } else if (event == Event::Return && any) {
            report(game::accounts::setActive(m_accounts[static_cast<std::size_t>(m_current)].uuid));
        } else if ((event == Event::Delete || isKey(event, "d")) && any) {
            const auto account = m_accounts[static_cast<std::size_t>(m_current)];
            App::get().push(confirmView("Remove " + account.name, "Remove the account?", [this, account] {
                report(game::accounts::remove(account.uuid));
            }));
        } else {
            return false;
        }
        return true;
    }

    bool Focusable() const override { return true; }

   private:
    void load()
    {
        auto accounts = game::accounts::load();
        if (accounts) {
            m_accounts = std::move(*accounts);
        } else {
            m_message = accounts.error();
        }
        m_current = std::clamp(m_current, 0, std::max(0, static_cast<int>(m_accounts.size()) - 1));
    }

    void report(const core::Status& status)
    {
        m_message = status ? std::string() : status.error();
        load();
    }

    std::function<void()> m_changed;
    std::vector<game::accounts::Account> m_accounts;
    int m_current = 0;
    std::string m_message;
};

}  // namespace

Component accountsView(std::function<void()> changed)
{
    return Make<AccountsView>(std::move(changed));
}

}  // namespace tui
