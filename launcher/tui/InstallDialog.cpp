// SPDX-License-Identifier: GPL-3.0-only
#include "tui/InstallDialog.h"


#include <algorithm>

#include <Tui/ZButton.h>
#include <Tui/ZVBoxLayout.h>

#include "Application.h"
#include "ResourceDownloadTask.h"
#include "Version.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/mod/ModFolderModel.h"
#include "minecraft/mod/tasks/GetModDependenciesTask.h"
#include "modplatform/flame/FlameAPI.h"
#include "modplatform/modrinth/ModrinthAPI.h"
#include "tasks/ConcurrentTask.h"
#include "tui/IconList.h"
#include "tui/ImageCache.h"
#include "tui/LogView.h"
#include "tui/Widgets.h"

using Widgets::label;
using Widgets::row;

InstallDialog::InstallDialog(Tui::ZWidget* parent, MinecraftInstance* instance, ResourceFolderModel* folder, ModPlatform::ResourceType type)
    : Tui::ZDialog(parent), m_instance(instance), m_folder(folder), m_type(type)
{
    auto* profile = instance->getPackProfile();
    profile->reload(Net::Mode::Offline);
    m_minecraft = profile->getComponentVersion("net.minecraft");
    m_loaders = profile->getSupportedModLoaders();

    Widgets::setupDialog(this, tr("Install %1 for Minecraft %2").arg(ModPlatform::ResourceTypeUtils::getName(type), m_minecraft));
    setOptions(CloseOption | DeleteOnClose);
    setGeometry(parent->geometry().adjusted(6, 3, -6, -3));
    m_query = new Tui::ZInputBox(this);
    m_curseForge = new Tui::ZCheckBox(Tui::withMarkup, tr("<m>C</m>urseForge"), this);
    m_curseForge->setEnabled(APPLICATION->capabilities() & Application::SupportsFlame);
    auto* searchButton = new Tui::ZButton(Tui::withMarkup, tr("Search"), this);
    searchButton->setDefault(true);
    m_results = new IconList(this);
    auto* layout = new Tui::ZVBoxLayout();
    layout->setSpacing(1);
    layout->add(row({ label(this, tr("<m>S</m>earch"), m_query), m_query, m_curseForge, searchButton }));
    layout->addWidget(m_results);
    layout->addWidget(new Tui::ZLabel(tr("Enter in the list installs the newest file that fits (with its dependencies)."), this));
    setLayout(layout);

    connect(searchButton, &Tui::ZButton::clicked, this, [this] {
        search();
        m_results->setFocus();
    });
    connect(m_curseForge, &Tui::ZCheckBox::stateChanged, this, &InstallDialog::search);
    m_results->activated = [this](int) { install(); };
    connect(ImageCache::instance(), &ImageCache::loaded, this, &InstallDialog::showResults);
    m_query->setFocus();
    search();
}

const ResourceAPI& InstallDialog::api() const
{
    if (m_curseForge->checkState() == Qt::Checked) {
        return FlameAPI::get();
    }
    return ModrinthAPI::get();
}

void InstallDialog::search()
{
    ResourceAPI::SearchArgs args{ .type = m_type, .search = m_query->text(), .sorting = api().getSortingMethods().first() };
    if (isMod()) {
        args.loaders = m_loaders;
        args.versions = std::vector<Version>{ Version(m_minecraft) };
    }
    auto [job, results] = api().searchProjectsTask(args);
    m_job = job;
    m_packs.clear();
    m_status = tr("Searching…");
    showResults();
    connect(job.get(), &Task::finished, this, [this, job, results] {
        if (m_job != job) {
            return;  // a newer search replaced this one
        }
        for (const auto& pack : *results) {
            m_packs << std::make_shared<ModPlatform::IndexedPack>(pack);
        }
        m_status = !job->wasSuccessful() ? tr("Search failed: %1").arg(job->failReason()) : m_packs.isEmpty() ? tr("Nothing found.") : QString();
        m_results->setCurrent(0);
        showResults();
    });
    job->start();
}

void InstallDialog::showResults()
{
    QList<IconList::Item> items;
    for (const auto& pack : std::as_const(m_packs)) {
        items.append({ QString("%1 — %2").arg(pack->name, pack->description.simplified()), ImageCache::instance()->fromUrl(QUrl(pack->logoUrl), 64) });
    }
    if (!m_status.isEmpty()) {
        items = { { m_status } };
    }
    m_results->setItems(items);
}

void InstallDialog::install()
{
    const int row = m_results->current();
    if (row < 0 || row >= m_packs.size()) {
        return;
    }
    auto pack = m_packs[row];
    ResourceAPI::VersionSearchArgs args{ .pack = pack, .resourceType = m_type };
    if (isMod()) {
        args.mcVersions = std::vector<Version>{ Version(m_minecraft) };
        args.loaders = m_loaders;
    }
    ResourceAPI::Callback<QVector<ModPlatform::IndexedVersion>> callbacks;
    callbacks.onSucceed = [this, pack](QVector<ModPlatform::IndexedVersion>& versions) {
        // fits the instance; releases before betas, then the newest
        versions.removeIf([this](const ModPlatform::IndexedVersion& v) {
            const bool loaderFits = v.loaders.isEmpty() || std::ranges::any_of(m_loaders, [&v](auto l) { return v.loaders.contains(l); });
            return isMod() && (!v.mcVersion.contains(m_minecraft) || !loaderFits);
        });
        std::ranges::sort(versions, [](const auto& a, const auto& b) {
            const bool aRelease = a.versionType == ModPlatform::IndexedVersionType::Release;
            const bool bRelease = b.versionType == ModPlatform::IndexedVersionType::Release;
            return aRelease != bRelease ? aRelease : a.date > b.date;
        });
        if (versions.isEmpty()) {
            setWindowTitle(tr("%1 has nothing for Minecraft %2").arg(pack->name, m_minecraft));
            return;
        }
        download(pack, versions.first());
    };
    callbacks.onFail = [this](const QString& reason, int) { setWindowTitle(reason); };
    m_job = api().getProjectVersions(args, callbacks);
    setWindowTitle(tr("Looking up %1…").arg(pack->name));
    m_job->start();
}

void InstallDialog::download(const ModPlatform::IndexedPack::Ptr& pack, const ModPlatform::IndexedVersion& version)
{
    auto* root = parentWidget();
    auto* folder = m_folder;
    auto start = [root, folder, pack, version](const QList<std::shared_ptr<GetModDependenciesTask::PackDependency>>& dependencies) {
        auto* tasks = new ConcurrentTask(tr("Install %1").arg(pack->name), APPLICATION->settings()->get("NumberOfConcurrentDownloads").toInt());
        tasks->addTask(makeShared<ResourceDownloadTask>(pack, version, folder));
        for (const auto& dependency : dependencies) {
            tasks->addTask(makeShared<ResourceDownloadTask>(dependency->pack, dependency->version, folder, true, "dependency", pack->name));
        }
        LogView::runInDialog(root, tr("Installing %1").arg(pack->name), tasks, [folder](bool) { folder->update(); });
    };
    if (!isMod()) {
        start({});
        close();
        return;
    }
    auto selected = std::make_shared<GetModDependenciesTask::PackDependency>(pack, version);
    auto dependencies = makeShared<GetModDependenciesTask>(m_instance, static_cast<ModFolderModel*>(m_folder), QList{ selected });
    m_job = dependencies;
    setWindowTitle(tr("Finding what %1 needs…").arg(pack->name));
    connect(dependencies.get(), &Task::finished, this, [this, dependencies, start] {
        start(dependencies->getDependecies());
        close();
    });
    dependencies->start();
}
