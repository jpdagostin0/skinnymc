// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Tui.h"

#include <QCollator>
#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <deque>
#include <iostream>
#include <tuple>

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/terminal.hpp>

#include "Application.h"
#include "BuildConfig.h"
#include "FileSystem.h"
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/auth/AccountList.h"
#include "tui/CreateInstanceView.h"
#include "tui/HeadlessLaunch.h"
#include "tui/TerminalImage.h"

using namespace ftxui;

namespace {

constexpr std::size_t s_maxLogLines = 20000;
constexpr int s_previewLines = 200;

std::string toTerminal(const QString& in)
{
    QString out = in;
    out.replace('\t', "    ");
    while (out.endsWith('\n') || out.endsWith('\r')) {
        out.chop(1);
    }
    for (auto& c : out) {
        if (c.unicode() < 0x20) {
            c = ' ';
        }
    }
    return out.toStdString();
}

Color levelColor(MessageLevel level)
{
    switch (level.value()) {
        case MessageLevel::Launcher:
            return Color::Cyan;
        case MessageLevel::Warning:
            return Color::Yellow;
        case MessageLevel::Error:
        case MessageLevel::Fatal:
            return Color::Red;
        case MessageLevel::Debug:
        case MessageLevel::Trace:
            return Color::GrayDark;
        default:
            return Color::Default;
    }
}

/// "1.20.1, Fabric 0.16.9" from the instance's mmc-pack.json (read directly: the pack profile loads lazily).
QString describe(MinecraftInstance* instance)
{
    QHash<QString, QString> versions;
    QFile file(FS::PathCombine(instance->instanceRoot(), "mmc-pack.json"));
    if (file.open(QIODevice::ReadOnly)) {
        const auto components = QJsonDocument::fromJson(file.readAll()).object().value("components").toArray();
        for (const auto& component : components) {
            const auto object = component.toObject();
            versions.insert(object.value("uid").toString(), object.value("version").toString());
        }
    }
    QStringList parts{ versions.value("net.minecraft") };
    static const std::pair<const char*, const char*> s_loaders[] = {
        { "net.fabricmc.fabric-loader", "Fabric" }, { "org.quiltmc.quilt-loader", "Quilt" },
        { "net.neoforged", "NeoForge" },           { "net.minecraftforge", "Forge" },
        { "com.mumfrey.liteloader", "LiteLoader" },
    };
    for (const auto& [uid, name] : s_loaders) {
        if (const auto version = versions.value(uid); !version.isEmpty()) {
            parts << QString("%1 %2").arg(name, version);
        }
    }
    return parts.join(", ");
}

}  // namespace

struct Tui::State {
    struct Log {
        std::deque<std::pair<std::string, MessageLevel>> lines;
        std::string status;
        float progress = -1;
        int scroll = 0;  // lines scrolled up from the bottom; 0 follows the end
    };
    struct Row {
        QString id;
        std::string name;
        std::string info;
    };

    explicit State(Tui* owner) : q(owner) {}

    Tui* q;
    ScreenInteractive screen = ScreenInteractive::Fullscreen();
    std::unique_ptr<Loop> loop;
    QTimer timer;

    std::vector<Row> rows;
    std::vector<std::string> entries;
    int selected = 0;
    int view = 0;  // 0: instance list, 1: log of the selected instance
    std::string account;
    std::string message;

    bool askName = false;
    bool askQuit = false;
    std::string newName;
    QString launchAfterName;

    QHash<QString, Log> logs;
    QHash<QString, HeadlessLaunch*> launches;

    CreateInstanceView* create = nullptr;
    // what is drawn with the kitty graphics protocol: image id, cell box, terminal size
    std::optional<std::tuple<std::uint32_t, int, int, int, int, int, int>> placed;
    QSet<std::uint32_t> transmitted;

    ftxui::Component root;

    QString selectedId() const { return selected >= 0 && selected < static_cast<int>(rows.size()) ? rows[selected].id : QString(); }
    void redraw() { screen.PostEvent(Event::Custom); }

    void refreshInstances()
    {
        const QString current = selectedId();
        auto* list = APPLICATION->instances();
        std::vector<MinecraftInstance*> instances;
        for (int i = 0; i < list->count(); ++i) {
            instances.push_back(list->at(i));
        }
        QCollator collator;
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(instances.begin(), instances.end(),
                  [&](MinecraftInstance* a, MinecraftInstance* b) { return collator.compare(a->name(), b->name()) < 0; });

        rows.clear();
        entries.clear();
        for (auto* instance : instances) {
            rows.push_back({ instance->id(), instance->name().toStdString(), describe(instance).toStdString() });
            entries.push_back(rows.back().name);
        }
        selected = 0;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].id == current) {
                selected = static_cast<int>(i);
            }
        }
        redraw();
    }

    void refreshAccounts()
    {
        auto account = APPLICATION->accounts()->defaultAccount();
        this->account = account ? account->profileName().toStdString() : std::string();
        redraw();
    }

    void cycleAccount()
    {
        auto* accounts = APPLICATION->accounts();
        if (accounts->count() == 0) {
            askForName({});
            return;
        }
        int next = 0;
        for (int i = 0; i < accounts->count(); ++i) {
            if (accounts->at(i) == accounts->defaultAccount()) {
                next = (i + 1) % accounts->count();
            }
        }
        accounts->setDefaultAccount(accounts->at(next));
    }

    void askForName(const QString& launchAfter)
    {
        newName.clear();
        launchAfterName = launchAfter;
        askName = true;
    }

    void addAccount()
    {
        const QString name = QString::fromStdString(newName).trimmed();
        askName = false;
        if (name.isEmpty()) {
            return;
        }
        auto account = MinecraftAccount::createOffline(name);
        APPLICATION->accounts()->addAccount(account);
        APPLICATION->accounts()->setDefaultAccount(account);
        message = QObject::tr("Added offline account %1.").arg(name).toStdString();
        if (!launchAfterName.isEmpty()) {
            launch(launchAfterName);
        }
    }

    void appendLog(const QString& id, const QString& text, MessageLevel level)
    {
        auto& log = logs[id];
        for (const auto& line : text.split('\n')) {
            if (!line.isEmpty()) {
                log.lines.emplace_back(toTerminal(line), level);
            }
        }
        while (log.lines.size() > s_maxLogLines) {
            log.lines.pop_front();
        }
        redraw();
    }

    void launch(const QString& id)
    {
        auto* instance = APPLICATION->instances()->getInstanceById(id);
        if (!instance) {
            return;
        }
        if (launches.contains(id)) {
            view = 1;
            return;
        }
        auto account = APPLICATION->accounts()->defaultAccount();
        if (!account) {
            askForName(id);
            return;
        }

        auto& log = logs[id];
        log = {};
        log.status = QObject::tr("Starting").toStdString();
        auto* launch = new HeadlessLaunch(instance, account, nullptr, q);
        QObject::connect(launch, &HeadlessLaunch::logLine, q, [this, id](const QString& line, MessageLevel level) { appendLog(id, line, level); });
        QObject::connect(launch, &HeadlessLaunch::status, q, [this, id](const QString& text) {
            logs[id].status = text.toStdString();
            redraw();
        });
        QObject::connect(launch, &HeadlessLaunch::progress, q, [this, id](qint64 current, qint64 total) {
            logs[id].progress = total > 0 ? static_cast<float>(current) / static_cast<float>(total) : -1;
            redraw();
        });
        QObject::connect(launch, &HeadlessLaunch::finished, q, [this, id, launch](bool ok, const QString& reason) {
            auto& log = logs[id];
            log.progress = -1;
            log.status = ok ? QObject::tr("Exited").toStdString() : reason.toStdString();
            if (!ok) {
                appendLog(id, reason, MessageLevel::Error);
            }
            launches.remove(id);
            launch->deleteLater();
            redraw();
        });

        QString error;
        if (!launch->start(&error)) {
            appendLog(id, error, MessageLevel::Error);
            log.status = error.toStdString();
            launch->deleteLater();
            return;
        }
        launches.insert(id, launch);
        log.status = QObject::tr("Running").toStdString();
        view = 1;
    }

    void kill(const QString& id)
    {
        if (auto* launch = launches.value(id)) {
            launch->kill();
        }
    }

    void quit()
    {
        if (launches.isEmpty()) {
            screen.Exit();
        } else {
            askQuit = true;
        }
    }

    void killAllAndQuit()
    {
        for (auto* launch : std::as_const(launches)) {
            launch->kill();
        }
        screen.Exit();
    }

    Element renderLogLines(const QString& id, int maxLines)
    {
        const auto it = logs.constFind(id);
        if (it == logs.cend() || it->lines.empty()) {
            return text(QObject::tr("No log yet. Press Enter to launch.").toStdString()) | dim;
        }
        const int end = static_cast<int>(it->lines.size()) - std::min(it->scroll, static_cast<int>(it->lines.size()));
        const int begin = std::max(0, end - maxLines);
        Elements lines;
        for (int i = begin; i < end; ++i) {
            const auto& [line, level] = it->lines[i];
            lines.push_back(text(line) | color(levelColor(level)));
        }
        return vbox(std::move(lines)) | focusPositionRelative(0, 1) | yframe;
    }

    Element renderStatus(const QString& id)
    {
        const auto it = logs.constFind(id);
        if (it == logs.cend() || it->status.empty()) {
            return text(launches.contains(id) ? QObject::tr("Running").toStdString() : QObject::tr("Idle").toStdString()) | dim;
        }
        Elements parts{ text(it->status) };
        if (it->progress >= 0) {
            parts.push_back(text(" "));
            parts.push_back(gauge(it->progress) | flex);
        }
        return hbox(std::move(parts));
    }

    Element header(const std::string& title)
    {
        auto accountText = account.empty() ? text(QObject::tr("no account").toStdString()) | color(Color::Red) : text(account) | bold;
        return hbox({ text(" " + BuildConfig.LAUNCHER_DISPLAYNAME.toStdString() + " ") | bold | inverted, text(" " + title), filler(),
                      text(QObject::tr("Account: ").toStdString()), accountText, text(" ") });
    }

    Element renderList(Element menu)
    {
        const QString id = selectedId();
        Element detail;
        if (id.isEmpty()) {
            detail = text(QObject::tr("No instances yet. Press c to create one, or import a modpack with skinnymc --import <file>.").toStdString()) |
                     dim | center;
        } else {
            const auto& row = rows[selected];
            detail = vbox({ text(row.name) | bold, text(row.info) | dim, renderStatus(id), separator(), renderLogLines(id, s_previewLines) | flex });
        }
        const std::string keys = QObject::tr("Enter launch · c new instance · l log · k kill · a next account · n new account · q quit").toStdString();
        return vbox({
            header(QObject::tr("%n instance(s)", nullptr, static_cast<int>(rows.size())).toStdString()),
            hbox({ menu | vscroll_indicator | frame | size(WIDTH, LESS_THAN, 40), separator(), detail | flex }) | border | flex,
            text(message) | color(Color::Yellow),
            text(keys) | dim,
        });
    }

    Element renderLog()
    {
        const QString id = selectedId();
        const std::string name = id.isEmpty() ? std::string() : rows[selected].name;
        const int height = std::max(5, Terminal::Size().dimy - 5);
        const std::string keys = QObject::tr("Esc back · ↑↓ PgUp PgDn scroll · End follow · k kill · q quit").toStdString();
        return vbox({
            header(name),
            vbox({ renderStatus(id), separator(), renderLogLines(id, height) | flex }) | border | flex,
            text(keys) | dim,
        });
    }

    bool scrollLog(int delta)
    {
        auto& log = logs[selectedId()];
        log.scroll = std::clamp(log.scroll + delta, 0, std::max(0, static_cast<int>(log.lines.size()) - 1));
        return true;
    }

    bool onEvent(const Event& event)
    {
        if (*create->shown()) {
            return create->onEvent(event);
        }
        if (askName) {
            if (event == Event::Escape) {
                askName = false;
                return true;
            }
            return false;
        }
        if (askQuit) {
            if (event == Event::Character('y') || event == Event::Character('Y')) {
                askQuit = false;
                killAllAndQuit();
            } else if (event.is_character() || event == Event::Escape || event == Event::Return) {
                askQuit = false;
            }
            return true;
        }
        if (event.is_character()) {
            message.clear();
        }
        if (event == Event::Character('q')) {
            quit();
            return true;
        }
        if (event == Event::Character('k')) {
            kill(selectedId());
            return true;
        }
        if (event == Event::Character('a')) {
            cycleAccount();
            return true;
        }
        if (event == Event::Character('n')) {
            askForName({});
            return true;
        }
        if (event == Event::Character('c')) {
            create->open();
            return true;
        }
        if (view == 0) {
            if (event == Event::Character('l') || event == Event::ArrowRight) {
                view = 1;
                return true;
            }
            return false;
        }
        if (event == Event::Escape || event == Event::Character('l') || event == Event::ArrowLeft || event == Event::Backspace) {
            view = 0;
            return true;
        }
        if (event == Event::ArrowUp) {
            return scrollLog(1);
        }
        if (event == Event::ArrowDown) {
            return scrollLog(-1);
        }
        if (event == Event::PageUp) {
            return scrollLog(20);
        }
        if (event == Event::PageDown) {
            return scrollLog(-20);
        }
        if (event == Event::End) {
            logs[selectedId()].scroll = 0;
            return true;
        }
        if (event == Event::Home) {
            return scrollLog(static_cast<int>(s_maxLogLines));
        }
        if (event == Event::Return) {
            launch(selectedId());
            return true;
        }
        return true;
    }

    void build()
    {
        auto menuOption = MenuOption::Vertical();
        menuOption.on_enter = [this] { launch(selectedId()); };
        menuOption.entries_option.transform = [this](const EntryState& state) {
            const bool running = state.index >= 0 && state.index < static_cast<int>(rows.size()) && launches.contains(rows[state.index].id);
            auto entry = hbox({ text(running ? "▶ " : "  ") | color(Color::Green), text(state.label) });
            if (state.active) {
                entry = entry | inverted;
            }
            return entry;
        };
        auto menu = Menu(&entries, &selected, menuOption);
        auto listView = Renderer(menu, [this, menu] { return renderList(menu->Render()); });
        auto logView = Renderer([this] { return renderLog(); });
        auto views = Container::Tab({ listView, logView }, &view);

        InputOption inputOption;
        inputOption.multiline = false;
        inputOption.placeholder = QObject::tr("player name").toStdString();
        inputOption.on_enter = [this] { addAccount(); };
        auto input = Input(&newName, inputOption);
        auto nameModal = Renderer(input, [input] {
            return window(text(QObject::tr(" New offline account ").toStdString()),
                          vbox({ input->Render() | size(WIDTH, GREATER_THAN, 30), text(QObject::tr("Enter to add · Esc to cancel").toStdString()) | dim }));
        });
        auto quitModal = Renderer([] {
            return window(text(QObject::tr(" Quit ").toStdString()),
                          text(QObject::tr("Minecraft is still running. Kill it and quit? [y/N]").toStdString()));
        });

        create = new CreateInstanceView([this] { redraw(); }, [this](const QString& text) { message = text.toStdString(); }, q);
        QObject::connect(create, &CreateInstanceView::created, q, [this](const QString& name) {
            refreshInstances();
            for (std::size_t i = 0; i < rows.size(); ++i) {
                if (QString::fromStdString(rows[i].name) == name) {
                    selected = static_cast<int>(i);
                }
            }
            redraw();
        });

        root = CatchEvent(views | Modal(nameModal, &askName) | Modal(quitModal, &askQuit) | Modal(create->component(), create->shown()),
                          [this](const Event& event) { return onEvent(event); });
    }

    /// Draws (or removes) the kitty-protocol picture after FTXUI has drawn the frame.
    void syncImages(bool exiting = false)
    {
        std::optional<CreateInstanceView::Art> art;
        if (!exiting) {
            art = create->kittyArt();
        }
        decltype(placed) wanted;
        if (art && art->box.x_max > art->box.x_min) {
            const auto size = Terminal::Size();
            wanted = std::make_tuple(art->id, art->box.x_min, art->box.y_min, art->box.x_max - art->box.x_min + 1,
                                     art->box.y_max - art->box.y_min + 1, size.dimx, size.dimy);
        }
        if (wanted == placed) {
            if (exiting && !transmitted.isEmpty()) {
                std::cout << TerminalImage::kittyFree() << std::flush;
                transmitted.clear();
            }
            return;
        }
        std::string out;
        if (placed) {
            out += TerminalImage::kittyRemovePlacements();
        }
        if (wanted) {
            const auto [id, x, y, columns, rows, dimx, dimy] = *wanted;
            if (!transmitted.contains(id)) {
                out += TerminalImage::kittyTransmit(id, *art->image);
                transmitted.insert(id);
            }
            out += TerminalImage::kittyPlace(id, x, y, columns, rows);
        }
        if (exiting && !transmitted.isEmpty()) {
            out += TerminalImage::kittyFree();
        }
        placed = wanted;
        std::cout << out << std::flush;
    }
};

Tui::Tui(QObject* parent) : QObject(parent), m_state(std::make_unique<State>(this)) {}

Tui::~Tui() = default;

void Tui::start()
{
    auto* state = m_state.get();
    state->build();
    state->refreshInstances();
    state->refreshAccounts();

    auto* instances = APPLICATION->instances();
    connect(instances, &QAbstractItemModel::rowsInserted, this, [state] { state->refreshInstances(); });
    connect(instances, &QAbstractItemModel::rowsRemoved, this, [state] { state->refreshInstances(); });
    connect(instances, &QAbstractItemModel::dataChanged, this, [state] { state->refreshInstances(); });
    connect(instances, &QAbstractItemModel::modelReset, this, [state] { state->refreshInstances(); });
    connect(APPLICATION->accounts(), &AccountList::listChanged, this, [state] { state->refreshAccounts(); });
    connect(APPLICATION->accounts(), &AccountList::defaultAccountChanged, this, [state] { state->refreshAccounts(); });

    // FTXUI reads the terminal without blocking, so its loop is pumped from the Qt event loop.
    state->loop = std::make_unique<Loop>(&state->screen, state->root);
    connect(&state->timer, &QTimer::timeout, this, [state] {
        if (!state->loop) {
            return;
        }
        state->loop->RunOnce();
        state->syncImages(state->loop->HasQuitted());
        if (state->loop->HasQuitted()) {
            state->timer.stop();
            state->loop.reset();  // restores the terminal
            QCoreApplication::quit();
        }
    });
    state->timer.start(25);
}
