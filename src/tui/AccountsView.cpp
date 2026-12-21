// SPDX-License-Identifier: GPL-3.0-only
#include <vector>

#include "game/Accounts.h"
#include "tui/App.h"
#include "tui/Dialogs.h"
#include "tui/View.h"
#include "tui/Views.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

using game::accounts::Account;
using game::accounts::AccountType;

class AccountsView : public View {
   public:
    explicit AccountsView(std::function<void()> changed) : m_changed(std::move(changed)) { load(); }

    Element OnRender() override
    {
        Elements rows;
        for (std::size_t i = 0; i < m_accounts.size(); ++i) {
            const auto& account = m_accounts[i];
            rows.push_back(hbox({ text(account.active ? " ● " : "   "), text(account.name) | bold,
                                  text("  " + game::accounts::serverName(account)), text("  " + account.uuid) | dim, filler() }) |
                           highlight(static_cast<int>(i) == m_current, true));
        }
        if (rows.empty()) {
            rows.push_back(text(" No accounts yet. Press a for an offline account, y to log in on Ely.by or another server.") | dim);
        }
        Footer keys{ { "Enter", "use" }, { "a", "offline" }, { "y", "Ely.by/server" } };
        if (selected() && selected()->type == AccountType::Yggdrasil) {
            keys.push_back({ "l", "re-login" });
        }
        keys.push_back({ "Del", "remove" });
        keys.push_back({ "Esc", "back" });
        return vbox({ header("Accounts", m_busy ? "logging in…" : "offline and authlib-injector servers"), separator(),
                      vbox(std::move(rows)) | flex, separator(), footer(keys, m_message) });
    }

    bool OnEvent(Event event) override
    {
        if (moveCursor(event, m_current, static_cast<int>(m_accounts.size()), 10)) {
            return true;
        }
        if (event == Event::Escape || isKey(event, "q")) {
            App::get().pop();
            m_changed();
        } else if (m_busy) {
            return true;
        } else if (isKey(event, "a") || isKey(event, "o")) {
            App::get().push(promptView("Add an offline account", "Player name:", "", [this](const std::string& name) {
                if (auto account = game::accounts::add(name); !account) {
                    m_message = account.error();
                }
                load();
            }));
        } else if (isKey(event, "y")) {
            addServerAccount();
        } else if (isKey(event, "l") && selected() && selected()->type == AccountType::Yggdrasil) {
            const auto account = *selected();
            App::get().push(promptView("Log in again as " + account.name + " on " + game::accounts::serverName(account), "Password:", "",
                                       [this, account](const std::string& password) {
                                           work("Logged in again.", [uuid = account.uuid, password] {
                                               return game::accounts::login(uuid, password);
                                           });
                                       },
                                       true));
        } else if (event == Event::Return && selected()) {
            report(game::accounts::setActive(selected()->uuid));
        } else if ((event == Event::Delete || isKey(event, "d")) && selected()) {
            const auto account = *selected();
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
    using Footer = KeyHints;

    const Account* selected() const
    {
        return m_current < static_cast<int>(m_accounts.size()) ? &m_accounts[static_cast<std::size_t>(m_current)] : nullptr;
    }

    /// Server, then login, then password, each its own prompt.
    void addServerAccount()
    {
        App::get().push(promptView("Log in on an authlib-injector server", "Server (ely.by or its address):", "ely.by", [this](const std::string& server) {
            App::get().push(promptView("Log in on " + server, "E-mail or player name:", "", [this, server](const std::string& user) {
                App::get().push(promptView("Log in as " + user + " on " + server, "Password:", "",
                                           [this, server, user](const std::string& password) {
                                               work("Logged in.", [server, user, password]() -> core::Status {
                                                   auto account = game::accounts::addYggdrasil(server, user, password);
                                                   if (!account) {
                                                       return core::fail(account.error());
                                                   }
                                                   return {};
                                               });
                                           },
                                           true));
            }));
        }));
    }

    /// Runs a login (network) on a worker and shows its outcome.
    void work(std::string done, std::function<core::Status()> task)
    {
        m_busy = true;
        m_message = "Logging in…";
        auto weak = weak_from_this();
        App::get().spawn([weak, done = std::move(done), task = std::move(task)](std::stop_token) {
            auto status = task();
            App::get().post([weak, done, status = std::move(status)] {
                if (auto self = std::static_pointer_cast<AccountsView>(weak.lock())) {
                    self->m_busy = false;
                    self->load();
                    self->m_message = status ? done : status.error();
                }
            });
        });
    }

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
    std::vector<Account> m_accounts;
    int m_current = 0;
    bool m_busy = false;
    std::string m_message;
};

}  // namespace

Component accountsView(std::function<void()> changed)
{
    return Make<AccountsView>(std::move(changed));
}

}  // namespace tui
