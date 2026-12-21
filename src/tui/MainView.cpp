// SPDX-License-Identifier: GPL-3.0-only
#include "tui/MainView.h"

#include <chrono>
#include <format>

#include "content/Import.h"
#include "game/Accounts.h"
#include "instances/InstanceList.h"
#include "tui/App.h"
#include "tui/Describe.h"
#include "tui/Dialogs.h"
#include "tui/GameRuns.h"
#include "tui/JobView.h"
#include "tui/LogView.h"
#include "tui/VersionArt.h"
#include "tui/Views.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

std::string formatLaunch(std::int64_t ms)
{
    if (ms <= 0) {
        return "never";
    }
    const auto time = std::chrono::floor<std::chrono::minutes>(std::chrono::sys_time<std::chrono::milliseconds>(std::chrono::milliseconds(ms)));
    return std::format("{:%Y-%m-%d %H:%M} UTC", time);
}

std::shared_ptr<instances::Instance> findInstance(const std::string& id)
{
    return instances::InstanceList::get().find(id);
}

}  // namespace

MainView::MainView() = default;

void MainView::reload()
{
    auto weak = weak_from_this();
    App::get().spawn([weak](std::stop_token) {
        auto& list = instances::InstanceList::get();
        auto status = list.reload();
        std::vector<InstanceRow> rows;
        for (const auto& instance : list.all()) {
            InstanceRow row{ instance->id(), instance->name(), "", "", list.group(instance->id()), formatLaunch(instance->lastLaunch()) };
            if (auto profile = instance->profile()) {
                row.detail = versionLine(*profile);
                row.minecraftVersion = profile->minecraftVersion();
            } else {
                row.detail = profile.error();
            }
            rows.push_back(std::move(row));
        }
        const auto account = game::accounts::active();
        std::string accountName = account ? account->name : "none";
        if (account && account->type == game::accounts::AccountType::Yggdrasil) {
            accountName += " (" + game::accounts::serverName(*account) + ")";
        }
        App::get().post([weak, rows = std::move(rows), accountName, error = status ? std::string() : status.error()]() mutable {
            if (auto self = std::static_pointer_cast<MainView>(weak.lock())) {
                self->setRows(std::move(rows));
                self->setAccount(accountName);
                if (!error.empty()) {
                    self->setMessage(error);
                }
            }
        });
    });
}

void MainView::setRows(std::vector<InstanceRow> rows)
{
    // keep the selection on the same instance across reloads
    const std::string current = selected() ? selected()->id : std::string();
    m_rows = std::move(rows);
    std::vector<IconItem> items;
    int index = 0;
    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        const auto version = m_rows[i].minecraftVersion;
        items.push_back({ [version] { return VersionArt::get().picture(version); }, m_rows[i].name, m_rows[i].detail, std::nullopt });
        if (m_rows[i].id == current) {
            index = static_cast<int>(i);
        }
    }
    m_list.setItems(std::move(items));
    m_list.setCurrent(index);
}

const InstanceRow* MainView::selected() const
{
    if (m_rows.empty()) {
        return nullptr;
    }
    return &m_rows[static_cast<std::size_t>(m_list.current())];
}

Element MainView::OnRender()
{
    Element info;
    if (const auto* row = selected()) {
        auto run = GameRuns::get().find(row->id);
        Elements lines = { text(row->name) | bold, text(row->detail), text("ID: " + row->id) | dim };
        if (!row->group.empty()) {
            lines.push_back(text("Group: " + row->group) | dim);
        }
        lines.push_back(text("Last launched: " + row->lastLaunch) | dim);
        lines.push_back(text(""));
        lines.push_back(text("Status: " + (run ? run->status : std::string("not running"))));
        if (run) {
            lines.push_back(separator());
            Elements log;
            for (const auto& line : run->lines) {
                log.push_back(text(line.text) | levelStyle(line.level));
            }
            lines.push_back(vbox(std::move(log)) | focusPositionRelative(0, 1) | frame | flex);
        }
        info = vbox(std::move(lines)) | flex;
    } else {
        info = vbox({ text("No instances yet.") | bold, text(""), paragraph("Press n to create one, i to import a modpack or an instance "
                                                                             "(file or URL), or m to search for modpacks.") });
    }
    const KeyHints keys = { { "Enter", "launch" }, { "n", "new" }, { "e", "edit" }, { "k", "kill" }, { "l", "log" },
                            { "a/o", "account" }, { "q", "quit" }, { "F10", "menu" } };
    return vbox({ header("SkinnyMC", "Account: " + m_account), separator(),
                  hbox({ m_list.render(true, "No instances.") | size(WIDTH, EQUAL, 40), separator(), hbox({ text(" "), info }) | flex }) | flex,
                  separator(), footer(keys, m_message) });
}

bool MainView::OnEvent(Event event)
{
    if (event == Event::Custom) {
        return false;
    }
    if (m_list.handle(event)) {
        return true;
    }
    m_message.clear();
    const auto* row = selected();
    if (event == Event::Return) {
        launch();
    } else if (isKey(event, "n")) {
        App::get().push(createView([this] { reload(); }));
    } else if (isKey(event, "e") && row) {
        if (auto instance = findInstance(row->id)) {
            App::get().push(editView(instance, [this] { reload(); }));
        }
    } else if (isKey(event, "k") && row) {
        if (!GameRuns::get().kill(row->id)) {
            m_message = "The game isn't running.";
        }
    } else if (isKey(event, "l") && row) {
        if (auto run = GameRuns::get().find(row->id)) {
            App::get().push(logView(row->id, row->name, run));
        } else {
            m_message = "It hasn't been launched yet.";
        }
    } else if (isKey(event, "a")) {
        nextAccount();
    } else if (isKey(event, "o")) {
        addAccount();
    } else if (isKey(event, "u")) {
        App::get().push(accountsView([this] { reload(); }));
    } else if (isKey(event, "r") && row) {
        rename();
    } else if (isKey(event, "c") && row) {
        copy();
    } else if ((isKey(event, "d") || event == Event::Delete) && row) {
        remove();
    } else if (isKey(event, "i")) {
        import();
    } else if (isKey(event, "m")) {
        App::get().push(installView(nullptr, content::Kind::Modpack, [this] { reload(); }));
    } else if (isKey(event, "s")) {
        App::get().push(settingsView(nullptr));
    } else if (event == Event::F5) {
        reload();
    } else if (event == Event::F10) {
        openMenu();
    } else if (isKey(event, "q")) {
        App::get().quit();
    } else {
        return false;
    }
    return true;
}

void MainView::launch()
{
    const auto* row = selected();
    if (!row) {
        return;
    }
    auto instance = findInstance(row->id);
    if (!instance) {
        m_message = "The instance is gone; press F5 to reload.";
        return;
    }
    GameRuns::get().start(instance, {});
    m_message = "Launching " + row->name + "…";
}

void MainView::nextAccount()
{
    auto accounts = game::accounts::load();
    if (!accounts) {
        m_message = accounts.error();
        return;
    }
    if (accounts->empty()) {
        m_message = "There are no accounts; press o to add one.";
        return;
    }
    std::size_t next = 0;
    for (std::size_t i = 0; i < accounts->size(); ++i) {
        if ((*accounts)[i].active) {
            next = (i + 1) % accounts->size();
        }
    }
    if (auto status = game::accounts::setActive((*accounts)[next].uuid); !status) {
        m_message = status.error();
        return;
    }
    m_account = (*accounts)[next].name;
}

void MainView::addAccount()
{
    App::get().push(promptView("Add an offline account", "Player name:", "", [this](const std::string& name) {
        if (auto account = game::accounts::add(name); !account) {
            m_message = account.error();
        } else {
            game::accounts::setActive(account->uuid);
            m_account = account->name;
        }
    }));
}

void MainView::rename()
{
    const auto row = *selected();
    App::get().push(promptView("Rename " + row.name, "New name:", row.name, [this, row](const std::string& name) {
        auto instance = findInstance(row.id);
        if (!instance) {
            return;
        }
        if (auto status = instance->setName(name); !status) {
            m_message = status.error();
        }
        reload();
    }));
}

void MainView::copy()
{
    const auto row = *selected();
    App::get().push(promptView("Copy " + row.name, "Name of the copy:", row.name + " (copy)", [this, row](const std::string& name) {
        App::get().push(jobView("Copying " + row.name, [row, name](core::Job& job) -> core::Status {
            job.step("copy", "Copying the instance…");
            auto copy = instances::InstanceList::get().copy(row.id, name);
            if (!copy) {
                return core::fail(copy.error());
            }
            return {};
        }, [this](const core::Status&) { reload(); }));
    }));
}

void MainView::remove()
{
    const auto row = *selected();
    App::get().push(confirmView("Delete " + row.name, "Delete the instance and all its worlds?", [this, row] {
        if (auto status = instances::InstanceList::get().remove(row.id); !status) {
            m_message = status.error();
        }
        reload();
    }));
}

void MainView::import()
{
    App::get().push(promptView("Import", "Path or URL:", "", [this](const std::string& source) {
        if (source.empty()) {
            return;
        }
        App::get().push(jobView("Importing " + source, [source](core::Job& job) -> core::Status {
            auto instance = content::importInstance(source, job);
            if (!instance) {
                return core::fail(instance.error());
            }
            job.info("Imported as " + (*instance)->name() + ".");
            return {};
        }, [this](const core::Status&) { reload(); }));
    }));
}

void MainView::openMenu()
{
    const auto* row = selected();
    std::vector<Choice> choices = {
        { "Launch", "Enter", [this] { launch(); } },
        { "New instance…", "n", [this] { App::get().push(createView([this] { reload(); })); } },
        { "Import (file or URL)…", "i", [this] { import(); } },
        { "Modpacks (search and install)…", "m", [this] { App::get().push(installView(nullptr, content::Kind::Modpack, [this] { reload(); })); } },
    };
    if (row) {
        const auto id = row->id;
        choices.push_back({ "Edit (mods, packs, settings, version)…", "e", [this, id] {
                               if (auto instance = findInstance(id)) {
                                   App::get().push(editView(instance, [this] { reload(); }));
                               }
                           } });
        choices.push_back({ "Rename…", "r", [this] { rename(); } });
        choices.push_back({ "Copy…", "c", [this] { copy(); } });
        choices.push_back({ "Delete…", "d", [this] { remove(); } });
        choices.push_back({ "Kill the game", "k", [id] { GameRuns::get().kill(id); } });
    }
    choices.push_back({ "Accounts…", "u", [this] { App::get().push(accountsView([this] { reload(); })); } });
    choices.push_back({ "Next account", "a", [this] { nextAccount(); } });
    choices.push_back({ "Add offline account…", "o", [this] { addAccount(); } });
    choices.push_back({ "Global settings…", "s", [] { App::get().push(settingsView(nullptr)); } });
    choices.push_back({ "Reload instances", "F5", [this] { reload(); } });
    choices.push_back({ "Quit", "q", [] { App::get().quit(); } });
    App::get().push(menuView("Menu", std::move(choices)));
}

}  // namespace tui
