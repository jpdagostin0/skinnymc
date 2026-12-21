// SPDX-License-Identifier: GPL-3.0-only
#include "tui/TerminalUi.h"

#include <QCollator>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>

#include <Tui/ZButton.h>
#include <Tui/ZCommandNotifier.h>
#include <Tui/ZDialog.h>
#include <Tui/ZHBoxLayout.h>
#include <Tui/ZInputBox.h>
#include <Tui/ZLabel.h>
#include <Tui/ZListView.h>
#include <Tui/ZMenubar.h>
#include <Tui/ZPalette.h>
#include <Tui/ZRoot.h>
#include <Tui/ZShortcut.h>
#include <Tui/ZTerminal.h>
#include <Tui/ZTextLine.h>
#include <Tui/ZVBoxLayout.h>
#include <Tui/ZWindow.h>

#include "Application.h"
#include "FileSystem.h"
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/auth/AccountList.h"
#include "tui/CreateDialog.h"
#include "tui/HeadlessLaunch.h"
#include "tui/IconList.h"
#include "tui/InstanceDialog.h"
#include "tui/LogView.h"
#include "tui/VersionArt.h"
#include "tui/Widgets.h"

namespace {

Tui::ZColor levelColor(MessageLevel level)
{
    switch (level.value()) {
        case MessageLevel::Launcher: return Tui::TerminalColor::cyan;
        case MessageLevel::Warning: return Tui::TerminalColor::yellow;
        case MessageLevel::Error:
        case MessageLevel::Fatal: return Tui::TerminalColor::brightRed;
        case MessageLevel::Debug:
        case MessageLevel::Trace: return Tui::TerminalColor::darkGray;
        default: return Tui::ZColor::defaultColor();
    }
}

/// Component versions from the instance's mmc-pack.json (read directly: the pack profile loads lazily).
QHash<QString, QString> components(MinecraftInstance* instance)
{
    QHash<QString, QString> versions;
    QFile file(FS::PathCombine(instance->instanceRoot(), "mmc-pack.json"));
    if (file.open(QIODevice::ReadOnly)) {
        for (const auto& component : QJsonDocument::fromJson(file.readAll()).object().value("components").toArray()) {
            versions.insert(component.toObject().value("uid").toString(), component.toObject().value("version").toString());
        }
    }
    return versions;
}

/// "1.20.1, Fabric 0.16.9"
QString describe(MinecraftInstance* instance)
{
    const auto versions = components(instance);
    QStringList parts{ versions.value("net.minecraft") };
    for (const auto loader : ModLoaderType::all()) {
        if (const auto version = versions.value(loader.componentId().value_or(QString())); !version.isEmpty()) {
            parts << QString("%1 %2").arg(loader.displayName(), version);
        }
    }
    return parts.join(", ");
}

/// The terminal's own background and text colour, with blue for selection and focus.
Tui::ZPalette theme()
{
    using C = Tui::TerminalColor;
    const Tui::ZColor none = Tui::ZColor::defaultColor();
    const std::pair<const char*, Tui::ZColor> common[] = {
        { "bg", none },
        { "frame.focused.fg", C::brightWhite },
        { "frame.focused.control.fg", C::brightBlue },
        { "frame.unfocused.fg", C::darkGray },
        { "text.fg", none },
        { "text.bg", none },
        { "control.fg", none },
        { "control.bg", none },
        { "control.focused.fg", C::brightWhite },
        { "control.focused.bg", none },
        { "control.disabled.fg", C::darkGray },
        { "control.disabled.bg", none },
        { "control.shortcut.fg", C::brightBlue },
        { "control.shortcut.bg", none },
        { "dataview.fg", none },
        { "dataview.bg", none },
        { "dataview.selected.fg", none },
        { "dataview.selected.bg", C::darkGray },
        { "dataview.selected.focused.fg", C::brightWhite },
        { "dataview.selected.focused.bg", C::blue },
        { "dataview.disabled.fg", C::darkGray },
        { "dataview.disabled.bg", none },
        { "dataview.disabled.selected.fg", none },
        { "dataview.disabled.selected.bg", C::darkGray },
        { "button.fg", none },
        { "button.bg", C::darkGray },
        { "button.default.fg", C::brightWhite },
        { "button.default.bg", C::darkGray },
        { "button.focused.fg", C::brightWhite },
        { "button.focused.bg", C::blue },
        { "button.disabled.fg", C::darkGray },
        { "button.disabled.bg", none },
        { "button.shortcut.fg", C::brightBlue },
        { "button.shortcut.bg", C::darkGray },
        { "lineedit.fg", none },
        { "lineedit.bg", C::darkGray },
        { "lineedit.focused.fg", C::brightWhite },
        { "lineedit.focused.bg", C::darkGray },
        { "lineedit.disabled.fg", C::darkGray },
        { "lineedit.disabled.bg", none },
        { "scrollbar.fg", C::darkGray },
        { "scrollbar.bg", none },
        { "scrollbar.control.fg", none },
        { "scrollbar.control.bg", none },
    };
    QList<Tui::ZPalette::ColorDef> colors{
        { "root.bg", none },         { "root.fg", none },           { "control.fg", none },        { "control.bg", none },
        { "menu.fg", none },         { "menu.bg", none },           { "menu.shortcut.fg", C::brightBlue },
        { "menu.shortcut.bg", none }, { "menu.disabled.fg", C::darkGray }, { "menu.disabled.bg", none },
        { "menu.selected.fg", C::brightWhite }, { "menu.selected.bg", C::blue }, { "menu.selected.shortcut.fg", C::brightWhite },
        { "menu.selected.shortcut.bg", C::blue }, { "menu.selected.disabled.fg", C::darkGray }, { "menu.selected.disabled.bg", C::blue },
    };
    for (const char* window : { "window.default.", "window.gray.", "window.cyan." }) {
        for (const auto& [key, color] : common) {
            colors.append({ QString::fromUtf8(window) + QString::fromUtf8(key), color });
        }
    }
    auto palette = Tui::ZPalette::black();
    palette.setColors(colors);
    return palette;
}

class Root : public Tui::ZRoot {
   public:
    ~Root() override { qDeleteAll(m_launches); }

   protected:
    void terminalChanged() override;

   private:
    void command(const char* name, const QString& key, std::function<void()> run);
    QString selectedId() const;
    void refreshInstances();
    void refreshAccount();
    void showSelected();
    void setMessage(const QString& text);
    void askForAccount(const QString& launchAfter);
    void launch(const QString& id);
    void quit();

    VersionArt* m_art = nullptr;
    QStringList m_ids;
    IconList* m_list = nullptr;
    Tui::ZWindow* m_main = nullptr;
    Tui::ZTextLine* m_info = nullptr;
    Tui::ZTextLine* m_status = nullptr;
    Tui::ZVBoxLayout* m_detail = nullptr;
    Tui::ZTextLine* m_footer = nullptr;
    QString m_account;
    QString m_message;
    QHash<QString, LogView*> m_logs;
    QHash<QString, QString> m_states;
    QHash<QString, HeadlessLaunch*> m_launches;
};

void Root::command(const char* name, const QString& key, std::function<void()> run)
{
    connect(new Tui::ZCommandNotifier(QString::fromUtf8(name), this), &Tui::ZCommandNotifier::activated, this, run);
    if (!key.isEmpty()) {
        m_list->onKey(key, run);
    }
}

void Root::terminalChanged()
{
    setPalette(theme());
    ensureCommandManager();
    auto* menu = new Tui::ZMenubar(this);
    menu->setItems({
        { tr("<m>I</m>nstance"), "", {}, { { tr("<m>L</m>aunch"), "Enter", "Launch", {} },
                                            { tr("<m>N</m>ew…"), "n", "New", {} },
                                            { tr("<m>E</m>dit (mods, settings)…"), "e", "Edit", {} },
                                            { tr("<m>K</m>ill"), "k", "Kill", {} },
                                            { tr("Full <m>l</m>og"), "l", "Log", {} },
                                            {},
                                            { tr("<m>Q</m>uit"), "q", "Quit", {} } } },
        { tr("<m>A</m>ccount"), "", {}, { { tr("<m>N</m>ext account"), "a", "NextAccount", {} },
                                           { tr("<m>A</m>dd offline account…"), "o", "AddAccount", {} } } },
    });

    m_main = new Tui::ZWindow(this);
    m_main->setBorderEdges({});
    m_main->setSizePolicyH(Tui::SizePolicy::Expanding);
    m_main->setSizePolicyV(Tui::SizePolicy::Expanding);
    m_art = new VersionArt(this);
    m_list = new IconList(m_main);
    m_list->setMinimumSize(36, 1);
    m_list->setSizePolicyH(Tui::SizePolicy::Fixed);
    m_info = new Tui::ZTextLine(m_main);
    m_status = new Tui::ZTextLine(m_main);
    m_detail = new Tui::ZVBoxLayout();
    m_detail->addWidget(m_info);
    m_detail->addWidget(m_status);
    auto* columns = new Tui::ZHBoxLayout();
    columns->setSpacing(1);
    columns->addWidget(m_list);
    columns->add(m_detail);
    m_main->setLayout(columns);
    m_footer = new Tui::ZTextLine(this);
    for (auto* line : { m_info, m_status, m_footer }) {
        line->setSizePolicyH(Tui::SizePolicy::Expanding);
    }

    auto* layout = new Tui::ZVBoxLayout();
    layout->addWidget(menu);
    layout->addWidget(m_main);
    layout->addWidget(m_footer);
    setLayout(layout);

    command("Launch", {}, [this] { launch(selectedId()); });
    command("New", "n", [this] {
        new CreateDialog(this, [this](const QString& name) {
            setMessage(tr("Created %1.").arg(name));
            refreshInstances();
            for (int row = 0; row < m_ids.size(); ++row) {
                if (APPLICATION->instances()->getInstanceById(m_ids[row])->name() == name) {
                    m_list->setCurrent(row);
                }
            }
        });
    });
    command("Edit", "e", [this] {
        if (auto* instance = APPLICATION->instances()->getInstanceById(selectedId())) {
            new InstanceDialog(this, instance, [this] { refreshInstances(); });
        }
    });
    command("Kill", "k", [this] {
        if (auto* launch = m_launches.value(selectedId())) {
            launch->kill();
        }
    });
    command("Log", "l", [this] {
        m_list->setVisible(false);
        if (auto* log = m_logs.value(selectedId())) {
            log->setFocus();
        }
        setMessage({});
    });
    connect(new Tui::ZShortcut(Tui::ZKeySequence::forKey(Tui::Key_Escape), m_main, Tui::WindowShortcut), &Tui::ZShortcut::activated, this, [this] {
        m_list->setVisible(true);
        m_list->setFocus();
        setMessage({});
    });
    command("NextAccount", "a", [] {
        auto* accounts = APPLICATION->accounts();
        int next = 0;
        for (int i = 0; i < accounts->count(); ++i) {
            if (accounts->at(i) == accounts->defaultAccount()) {
                next = (i + 1) % accounts->count();
            }
        }
        if (accounts->count() > 0) {
            accounts->setDefaultAccount(accounts->at(next));
        }
    });
    command("AddAccount", "o", [this] { askForAccount({}); });
    command("Quit", "q", [this] { quit(); });

    m_list->activated = [this](int) { launch(selectedId()); };
    m_list->currentChanged = [this](int) { showSelected(); };
    // instance icons are their Minecraft version's key art
    connect(m_art, &VersionArt::loaded, this, [this] { refreshInstances(); });
    auto* instances = APPLICATION->instances();
    connect(instances, &QAbstractItemModel::rowsInserted, this, [this] { refreshInstances(); });
    connect(instances, &QAbstractItemModel::rowsRemoved, this, [this] { refreshInstances(); });
    connect(instances, &QAbstractItemModel::dataChanged, this, [this] { refreshInstances(); });
    connect(instances, &QAbstractItemModel::modelReset, this, [this] { refreshInstances(); });
    connect(APPLICATION->accounts(), &AccountList::listChanged, this, [this] { refreshAccount(); });
    connect(APPLICATION->accounts(), &AccountList::defaultAccountChanged, this, [this] { refreshAccount(); });
    refreshInstances();
    refreshAccount();
    m_list->setFocus();
}

QString Root::selectedId() const
{
    return m_ids.value(m_list->current());
}

void Root::refreshInstances()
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
    std::ranges::sort(instances, [&](auto* a, auto* b) { return collator.compare(a->name(), b->name()) < 0; });
    QList<IconList::Item> items;
    m_ids.clear();
    for (auto* instance : instances) {
        m_ids << instance->id();
        const QString name = m_launches.contains(instance->id()) ? "▶ " + instance->name() : instance->name();
        items.append({ name, m_art->picture(components(instance).value("net.minecraft"), 128), describe(instance) });
        if (!m_logs.contains(instance->id())) {
            auto* log = new LogView(m_main);
            log->add(tr("No log yet. Press Enter to launch."), Tui::TerminalColor::darkGray);
            log->setVisible(false);
            m_detail->addWidget(log);
            m_logs.insert(instance->id(), log);
        }
    }
    m_list->setItems(items);
    m_main->setWindowTitle(tr("%n instance(s)", nullptr, static_cast<int>(m_ids.size())));
    m_list->setCurrent(std::max(0, static_cast<int>(m_ids.indexOf(current))));
    showSelected();
}

void Root::refreshAccount()
{
    auto account = APPLICATION->accounts()->defaultAccount();
    m_account = account ? account->profileName() : tr("none (o adds one)");
    setMessage(m_message);
}

void Root::setMessage(const QString& text)
{
    m_message = text;
    const QString keys = m_list->isVisible() ? tr("Enter launch · n new · e edit · k kill · l log · a/o account · q quit · F10 menu")
                                             : tr("↑↓ PgUp PgDn scroll · Esc back");
    m_footer->setText(m_message.isEmpty() ? tr(" Account: %1 │ %2").arg(m_account, keys) : tr(" Account: %1 │ %2").arg(m_account, m_message));
}

void Root::showSelected()
{
    const QString id = selectedId();
    auto* instance = APPLICATION->instances()->getInstanceById(id);
    m_info->setText(instance ? QString("%1 — %2").arg(instance->name(), describe(instance))
                             : tr("No instances yet. n creates one; skinnymc --import <file> imports a modpack."));
    m_status->setText(m_states.value(id, m_launches.contains(id) ? tr("Running") : tr("Idle")));
    for (auto it = m_logs.cbegin(); it != m_logs.cend(); ++it) {
        it.value()->setVisible(it.key() == id);
    }
}

void Root::askForAccount(const QString& launchAfter)
{
    Widgets::dialog(this, tr("New offline account"), [](Tui::ZDialog* d) { return new Tui::ZInputBox(d); }, [this, launchAfter](Tui::ZWidget* input) {
        const QString name = static_cast<Tui::ZInputBox*>(input)->text().trimmed();
        if (name.isEmpty()) {
            return;
        }
        auto account = MinecraftAccount::createOffline(name);
        APPLICATION->accounts()->addAccount(account);
        APPLICATION->accounts()->setDefaultAccount(account);
        setMessage(tr("Added offline account %1.").arg(name));
        if (!launchAfter.isEmpty()) {
            launch(launchAfter);
        }
    });
}

void Root::launch(const QString& id)
{
    auto* instance = APPLICATION->instances()->getInstanceById(id);
    if (!instance || m_launches.contains(id)) {
        return;
    }
    auto account = APPLICATION->accounts()->defaultAccount();
    if (!account) {
        askForAccount(id);
        return;
    }
    auto* log = m_logs.value(id);
    log->clear();
    auto* launch = new HeadlessLaunch(instance, account, nullptr, this);
    auto setState = [this, id](const QString& text) {
        m_states.insert(id, text);
        showSelected();
    };
    connect(launch, &HeadlessLaunch::logLine, log, [log](const QString& text, MessageLevel level) {
        for (const auto& line : text.split('\n', Qt::SkipEmptyParts)) {
            log->add(line, levelColor(level));
        }
    });
    connect(launch, &HeadlessLaunch::status, this, setState);
    connect(launch, &HeadlessLaunch::progress, log,
            [log](qint64 current, qint64 total) { log->setProgress(total > 0 ? static_cast<float>(current) / static_cast<float>(total) : -1); });
    connect(launch, &HeadlessLaunch::finished, this, [this, id, log, launch, setState](bool ok, const QString& reason) {
        log->setProgress(-1);
        if (!ok) {
            log->add(reason, levelColor(MessageLevel::Error));
        }
        m_launches.remove(id);
        launch->deleteLater();
        setState(ok ? tr("Exited") : reason);
        refreshInstances();
    });
    QString error;
    if (!launch->start(&error)) {
        log->add(error, levelColor(MessageLevel::Error));
        delete launch;
        return;
    }
    m_launches.insert(id, launch);
    setState(tr("Running"));
    refreshInstances();
}

void Root::quit()
{
    auto killAndQuit = [this] {
        for (auto* launch : std::as_const(m_launches)) {
            launch->kill();
        }
        QCoreApplication::quit();
    };
    if (m_launches.isEmpty()) {
        killAndQuit();
        return;
    }
    Widgets::confirm(this, tr("Quit"), tr("Minecraft is still running. Kill it and quit?"), killAndQuit);
}

}  // namespace

TerminalUi::TerminalUi(QObject* parent) : QObject(parent) {}

TerminalUi::~TerminalUi() = default;

void TerminalUi::start()
{
    if (!Tui::ZTerminal::isDefaultTerminalAvailable()) {
        std::fputs("SkinnyMC needs a terminal. Use --launch or --import to run it without one.\n", stderr);
        QCoreApplication::exit(1);
        return;
    }
    m_terminal = std::make_unique<Tui::ZTerminal>();
    m_root = std::make_unique<Root>();
    m_terminal->setMainWidget(m_root.get());
    m_terminal->setTitle(BuildConfig.LAUNCHER_DISPLAYNAME);
}
