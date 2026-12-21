// SPDX-License-Identifier: GPL-3.0-only
#include "tui/CreateInstanceView.h"

#include <algorithm>
#include <cmath>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/terminal.hpp>

#include "Application.h"
#include "InstanceList.h"
#include "Version.h"
#include "meta/Index.h"
#include "minecraft/VanillaInstanceCreationTask.h"
#include "tui/VersionArt.h"

using namespace ftxui;

namespace {

constexpr std::size_t s_logLines = 1000;

/// The newest loader version for \a minecraft: recommended ones first, like the old "Custom" page.
Meta::Version::Ptr pickLoaderVersion(const Meta::VersionList::Ptr& list, const QString& minecraft)
{
    Meta::Version::Ptr firstCompatible;
    for (const auto& version : list->versions()) {
        const auto& reqs = version->requiredSet();
        const auto parent = std::ranges::find_if(reqs, [](const Meta::Require& req) { return req.uid == "net.minecraft"; });
        if (parent != reqs.end() && parent->equalsVersion != minecraft) {
            continue;
        }
        if (version->isRecommended()) {
            return version;
        }
        if (!firstCompatible) {
            firstCompatible = version;
        }
    }
    return firstCompatible;
}

}  // namespace

CreateInstanceView::CreateInstanceView(std::function<void()> redraw, std::function<void(const QString&)> notify, QObject* parent)
    : QObject(parent)
    , m_redraw(std::move(redraw))
    , m_notify(std::move(notify))
    , m_art(new VersionArt(this))
    , m_kitty(TerminalImage::kittySupported())
{
    m_artRows = std::max(4, static_cast<int>(std::lround(m_artColumns / TerminalImage::cellAspect())));
    connect(m_art, &VersionArt::loaded, this, [this] { m_redraw(); });

    auto versionMenu = Menu(&m_versionEntries, &m_versionSelected);
    auto versions = Renderer(versionMenu, [this, versionMenu] { return renderVersions(versionMenu->Render()); });

    auto loaderMenu = Menu(&m_loaderEntries, &m_loaderSelected);
    auto loaders = Renderer(loaderMenu, [this, loaderMenu] {
        return window(text(tr(" Mod loader for Minecraft %1 ").arg(m_minecraft ? m_minecraft->descriptor() : QString()).toStdString()),
                      vbox({ loaderMenu->Render() | size(WIDTH, GREATER_THAN, 40), text(m_status) | color(Color::Yellow),
                             text(tr("Enter next · Esc back").toStdString()) | dim }));
    });

    InputOption nameOption;
    nameOption.multiline = false;
    auto nameInput = Input(&m_name, nameOption);
    auto name = Renderer(nameInput, [this, nameInput] {
        return window(text(tr(" Instance name ").toStdString()),
                      vbox({ nameInput->Render() | size(WIDTH, GREATER_THAN, 40), text(m_status) | color(Color::Yellow),
                             text(tr("Enter create · Esc back").toStdString()) | dim }));
    });

    auto busy = Renderer([this] {
        const auto terminal = Terminal::Size();
        const int width = std::max(40, terminal.dimx - 12);
        // the log grows with its lines until it fills the screen, then shows the newest ones
        const int rows = std::clamp(static_cast<int>(m_log.size()), 1, std::max(1, terminal.dimy - 10));
        Elements lines;
        for (auto it = m_log.end() - std::min<std::ptrdiff_t>(rows, static_cast<std::ptrdiff_t>(m_log.size())); it != m_log.end(); ++it) {
            lines.push_back(text(it->text));
        }
        Element bar = m_progress >= 0 ? hbox({ gauge(m_progress) | flex, text(" " + std::to_string(std::lround(m_progress * 100)) + "%") })
                                      : text(tr("Working…").toStdString()) | dim;
        return window(text(tr(" Creating %1 ").arg(QString::fromStdString(m_name)).toStdString()),
                      vbox({ bar, separator(), vbox(std::move(lines)) | dim | size(HEIGHT, EQUAL, rows) }) | size(WIDTH, EQUAL, width));
    });

    m_component = Container::Tab({ versions, loaders, name, busy }, &m_step);
}

CreateInstanceView::~CreateInstanceView() = default;

void CreateInstanceView::open()
{
    m_shown = true;
    m_step = Versions;
    m_filter.clear();
    m_status.clear();
    loadMinecraftVersions();
}

void CreateInstanceView::close()
{
    m_shown = false;
    m_redraw();
}

void CreateInstanceView::setStatus(const QString& text)
{
    m_status = text.toStdString();
    m_redraw();
}

void CreateInstanceView::loadMinecraftVersions()
{
    m_minecraftList = APPLICATION->metadataIndex()->get("net.minecraft");
    if (m_minecraftList->isLoaded()) {
        filterVersions();
        return;
    }
    if (m_loading) {
        return;
    }
    m_loading = true;
    m_loadTask = m_minecraftList->getLoadTask();
    connect(m_loadTask.get(), &Task::finished, this, [this] {
        m_loading = false;
        if (!m_loadTask->wasSuccessful()) {
            setStatus(tr("Couldn't load the Minecraft versions: %1").arg(m_loadTask->failReason()));
        }
        m_loadTask.reset();
        filterVersions();
    });
    m_loadTask->start();
    m_redraw();
}

void CreateInstanceView::filterVersions()
{
    const QString current = m_versionSelected >= 0 && m_versionSelected < static_cast<int>(m_versions.size())
                                ? m_versions[m_versionSelected]->descriptor()
                                : QString();
    const QString filter = QString::fromStdString(m_filter);
    m_versions.clear();
    m_versionEntries.clear();
    if (m_minecraftList) {
        for (const auto& version : m_minecraftList->versions()) {
            if (!m_snapshots && version->type() != "release") {
                continue;
            }
            if (!filter.isEmpty() && !version->descriptor().contains(filter, Qt::CaseInsensitive)) {
                continue;
            }
            m_versions.push_back(version);
            const bool release = version->type() == "release";
            m_versionEntries.push_back(version->descriptor().toStdString() + (release ? "" : "  (" + version->type().toStdString() + ")"));
        }
    }
    m_versionSelected = 0;
    for (std::size_t i = 0; i < m_versions.size(); ++i) {
        if (m_versions[i]->descriptor() == current) {
            m_versionSelected = static_cast<int>(i);
        }
    }
    m_redraw();
}

void CreateInstanceView::chooseVersion()
{
    if (m_versionSelected < 0 || m_versionSelected >= static_cast<int>(m_versions.size())) {
        return;
    }
    m_minecraft = m_versions[m_versionSelected];
    m_loaders = { std::nullopt };
    m_loaderEntries = { tr("None (vanilla)").toStdString() };
    const ::Version minecraftVersion(m_minecraft->descriptor());
    for (const auto loader : ModLoaderType::all()) {
        if (!loader.componentId().has_value() || !APPLICATION->metadataIndex()->hasUid(loader.componentId().value())) {
            continue;
        }
        if (const auto minimum = loader.minGameVersion(); minimum.has_value() && minecraftVersion < minimum.value()) {
            continue;
        }
        m_loaders.emplace_back(loader);
        m_loaderEntries.push_back(loader.displayName().toStdString());
    }
    m_loaderSelected = 0;
    m_status.clear();
    m_step = Loaders;
    m_redraw();
}

void CreateInstanceView::chooseLoader()
{
    const auto loader = m_loaders.at(m_loaderSelected);
    const QString minecraft = m_minecraft->descriptor();
    if (!loader) {
        m_loaderUid.clear();
        m_loaderVersion.reset();
        m_name = minecraft.toStdString();
        m_status.clear();
        m_step = Name;
        m_redraw();
        return;
    }

    m_loaderUid = loader->componentId().value();
    auto list = APPLICATION->metadataIndex()->get(m_loaderUid);
    auto pick = [this, list, minecraft, name = loader->displayName()] {
        m_loaderVersion = pickLoaderVersion(list, minecraft);
        if (!m_loaderVersion) {
            setStatus(tr("There is no %1 for Minecraft %2.").arg(name, minecraft));
            return;
        }
        m_name = QString("%1 %2").arg(minecraft, name).toStdString();
        m_status = tr("%1 %2").arg(name, m_loaderVersion->descriptor()).toStdString();
        m_step = Name;
        m_redraw();
    };
    if (list->isLoaded()) {
        pick();
        return;
    }
    setStatus(tr("Loading %1 versions…").arg(loader->displayName()));
    m_loadTask = list->getLoadTask();
    connect(m_loadTask.get(), &Task::finished, this, [this, pick] {
        const bool ok = m_loadTask->wasSuccessful();
        const QString reason = m_loadTask->failReason();
        m_loadTask.reset();
        if (!ok) {
            setStatus(tr("Couldn't load the loader versions: %1").arg(reason));
            return;
        }
        pick();
    });
    m_loadTask->start();
}

void CreateInstanceView::log(const QString& line, const QUuid& step)
{
    const auto text = line.simplified().toStdString();
    if (text.empty()) {
        return;
    }
    // a running step (e.g. a download) keeps one line that is updated in place
    if (!step.isNull()) {
        const auto it = std::ranges::find_if(m_log, [&step](const LogLine& l) { return l.step == step; });
        if (it != m_log.end()) {
            it->text = text;
            m_redraw();
            return;
        }
    }
    if (!m_log.empty() && m_log.back().text == text) {
        return;
    }
    m_log.push_back({ step, text });
    while (m_log.size() > s_logLines) {
        m_log.pop_front();
    }
    m_redraw();
}

void CreateInstanceView::create()
{
    const QString name = QString::fromStdString(m_name).trimmed();
    if (name.isEmpty()) {
        return;
    }
    auto* task = m_loaderVersion ? new VanillaCreationTask(m_minecraft, m_loaderUid, m_loaderVersion) : new VanillaCreationTask(m_minecraft);
    task->setName(name);
    m_createTask = APPLICATION->instances()->wrapInstanceTask(task);
    m_step = Busy;
    m_progress = -1;
    m_log.clear();
    m_stepText.clear();
    log(tr("Creating %1 (Minecraft %2%3)")
            .arg(name, m_minecraft->descriptor(), m_loaderVersion ? ", " + m_loaderUid + " " + m_loaderVersion->descriptor() : QString()));

    // the task's own status is only "Executing task n out of m"; its steps say what is going on
    connect(m_createTask, &Task::stepProgress, this, [this](const TaskStepProgress& step) {
        QString line = step.status;
        if (!step.details.isEmpty() && step.details != step.status) {
            line += line.isEmpty() ? step.details : ": " + step.details;
        }
        if (step.state == TaskStepState::Failed) {
            line = tr("Failed: %1").arg(line);
        }
        if (line.isEmpty() || m_stepText.value(step.uid) == line) {
            return;
        }
        m_stepText.insert(step.uid, line);
        log(line, step.uid);
    });
    connect(m_createTask, &Task::details, this, [this](const QString& text) { log(text); });
    connect(m_createTask, &Task::warningLogged, this, [this](const QString& text) { log(tr("Warning: %1").arg(text)); });
    connect(m_createTask, &Task::progress, this, [this](qint64 current, qint64 total) {
        m_progress = total > 0 ? static_cast<float>(current) / static_cast<float>(total) : -1;
        m_redraw();
    });
    connect(m_createTask, &Task::finished, this, [this, name] {
        const bool ok = m_createTask->wasSuccessful();
        const QString reason = m_createTask->failReason();
        m_createTask->deleteLater();
        m_createTask = nullptr;
        close();
        if (ok) {
            m_notify(tr("Created %1.").arg(name));
            emit created(name);
        } else {
            m_notify(tr("Couldn't create %1: %2").arg(name, reason));
        }
    });
    m_createTask->start();
}

bool CreateInstanceView::onEvent(const Event& event)
{
    if (m_step == Busy) {
        return true;
    }
    if (event == Event::Escape) {
        if (m_step == Versions) {
            close();
        } else {
            m_step = m_step == Name ? Loaders : Versions;
            m_status.clear();
        }
        return true;
    }
    if (m_step == Versions) {
        if (event == Event::Return) {
            chooseVersion();
            return true;
        }
        if (event == Event::Tab) {
            m_snapshots = !m_snapshots;
            filterVersions();
            return true;
        }
        if (event == Event::Backspace) {
            if (!m_filter.empty()) {
                m_filter.pop_back();
                filterVersions();
            }
            return true;
        }
        if (event.is_character()) {
            m_filter += event.character();
            filterVersions();
            return true;
        }
        return false;
    }
    if (m_step == Loaders && event == Event::Return) {
        chooseLoader();
        return true;
    }
    if (m_step == Name && event == Event::Return) {
        create();
        return true;
    }
    return false;
}

Element CreateInstanceView::renderVersions(Element menu)
{
    Element list;
    if (m_loading) {
        list = text(tr("Loading versions…").toStdString()) | dim;
    } else if (m_versions.empty()) {
        list = text(tr("No matching versions").toStdString()) | dim;
    } else {
        list = menu | vscroll_indicator | frame;
    }
    const std::string filter = m_filter.empty() ? tr("type to filter").toStdString() : m_filter;
    const std::string keys =
        (m_snapshots ? tr("Tab hide snapshots") : tr("Tab show snapshots")).toStdString() + tr(" · Enter next · Esc cancel").toStdString();
    return window(text(tr(" New instance: Minecraft version ").toStdString()),
                  vbox({
                      hbox({ text(tr("Filter: ").toStdString()), text(filter) | (m_filter.empty() ? dim : bold) }),
                      separator(),
                      hbox({ list | size(WIDTH, EQUAL, 28) | size(HEIGHT, EQUAL, m_artRows), separator(), renderArt() }),
                      text(m_status) | color(Color::Yellow),
                      text(keys) | dim,
                  }));
}

Element CreateInstanceView::renderArt()
{
    auto sized = [this](Element element) { return element | size(WIDTH, EQUAL, m_artColumns) | size(HEIGHT, EQUAL, m_artRows); };
    if (m_versionSelected < 0 || m_versionSelected >= static_cast<int>(m_versions.size())) {
        return sized(emptyElement());
    }
    const QString version = m_versions[m_versionSelected]->descriptor();
    const auto* image = m_art->image(version);
    if (!image) {
        const QString note = m_art->missing(version) ? tr("No picture for %1").arg(version) : tr("Loading picture…");
        return sized(text(note.toStdString()) | dim | center);
    }
    if (m_kitty) {
        // the picture is drawn over this box after the frame (see Tui's syncImages)
        return sized(emptyElement()) | reflect(m_artBox);
    }
    return sized(TerminalImage::halfBlocks(*image, m_artColumns, m_artRows));
}

std::optional<CreateInstanceView::Art> CreateInstanceView::kittyArt()
{
    if (!m_kitty || !m_shown || m_step != Versions || m_versionSelected < 0 || m_versionSelected >= static_cast<int>(m_versions.size())) {
        return std::nullopt;
    }
    const QString version = m_versions[m_versionSelected]->descriptor();
    const auto* image = m_art->image(version);
    if (!image) {
        return std::nullopt;
    }
    if (!m_artIds.contains(version)) {
        m_artIds.insert(version, static_cast<std::uint32_t>(m_artIds.size() + 1));
    }
    return Art{ m_artIds.value(version), image, m_artBox };
}
