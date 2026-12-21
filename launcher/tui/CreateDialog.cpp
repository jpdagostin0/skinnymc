// SPDX-License-Identifier: GPL-3.0-only
#include "tui/CreateDialog.h"

#include <QItemSelectionModel>
#include <QStringListModel>

#include <cmath>

#include <Tui/ZButton.h>
#include <Tui/ZCheckBox.h>
#include <Tui/ZHBoxLayout.h>
#include <Tui/ZInputBox.h>
#include <Tui/ZLabel.h>
#include <Tui/ZListView.h>
#include <Tui/ZVBoxLayout.h>

#include "Application.h"
#include "InstanceList.h"
#include "meta/Index.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/VanillaInstanceCreationTask.h"
#include "tui/LogView.h"
#include "tui/MetaVersions.h"
#include "tui/TerminalImage.h"
#include "tui/VersionArt.h"
#include "tui/Widgets.h"

using Widgets::label;
using Widgets::row;

namespace {

constexpr int s_artColumns = 36;

Tui::ZListView* listView(Tui::ZWidget* parent, QStringListModel* model, int width, int height)
{
    auto* view = new Tui::ZListView(parent);
    view->setModel(model);
    view->setFixedSize(width, height);
    return view;
}

}  // namespace

CreateDialog::CreateDialog(Tui::ZWidget* parent, std::function<void(const QString&)> done, MinecraftInstance* instance)
    : Tui::ZDialog(parent)
    , m_done(std::move(done))
    , m_instance(instance)
    , m_list(APPLICATION->metadataIndex()->get("net.minecraft"))
    , m_art(new VersionArt(this))
    , m_versionModel(new QStringListModel(this))
    , m_loaderModel(new QStringListModel(this))
{
    Widgets::setupDialog(this, instance ? tr("Version of %1").arg(instance->name()) : tr("New instance"));
    if (instance) {
        instance->getPackProfile()->reload(Net::Mode::Offline);
    }

    const int artRows = std::max(4, static_cast<int>(std::lround(s_artColumns / TerminalImage::cellAspect())));
    m_filter = new Tui::ZInputBox(this);
    m_snapshots = new Tui::ZCheckBox(Tui::withMarkup, tr("<m>S</m>napshots"), this);
    m_versions = listView(this, m_versionModel, 24, artRows - 2);
    m_image = new ImageView(this);
    m_image->setFixedSize(s_artColumns, artRows);
    m_loaderView = listView(this, m_loaderModel, 24, 7);
    m_name = new Tui::ZInputBox(this);
    auto* createButton = new Tui::ZButton(Tui::withMarkup, instance ? tr("<m>A</m>pply") : tr("<m>C</m>reate"), this);
    createButton->setDefault(true);
    auto* cancelButton = new Tui::ZButton(Tui::withMarkup, tr("Cancel"), this);

    auto* versionColumn = new Tui::ZVBoxLayout();
    versionColumn->add(row({ label(this, tr("<m>V</m>ersion"), m_filter), m_filter }));
    versionColumn->addWidget(m_versions);
    versionColumn->addWidget(m_snapshots);
    auto* top = new Tui::ZHBoxLayout();
    top->setSpacing(2);
    top->add(versionColumn);
    top->addWidget(m_image);
    auto* layout = new Tui::ZVBoxLayout();
    layout->setSpacing(1);
    layout->add(top);
    layout->add(row({ label(this, tr("<m>L</m>oader"), m_loaderView), m_loaderView }));
    auto* nameLabel = label(this, tr("<m>N</m>ame"), m_name);
    layout->add(row({ nameLabel, m_name }));
    // changing an instance's version keeps its name
    nameLabel->setVisible(!instance);
    m_name->setVisible(!instance);
    auto* buttons = row({ createButton, cancelButton });
    layout->add(buttons);
    setLayout(layout);

    connect(m_filter, &Tui::ZInputBox::textChanged, this, &CreateDialog::refilter);
    connect(m_snapshots, &Tui::ZCheckBox::stateChanged, this, &CreateDialog::refilter);
    connect(m_versions->selectionModel(), &QItemSelectionModel::currentChanged, this, &CreateDialog::versionChanged);
    connect(m_loaderView->selectionModel(), &QItemSelectionModel::currentChanged, this, &CreateDialog::suggestName);
    connect(m_art, &VersionArt::loaded, this, &CreateDialog::versionChanged);
    connect(createButton, &Tui::ZButton::clicked, this, &CreateDialog::create);
    // lists keep Enter for themselves, so it creates from there too
    connect(m_versions, &Tui::ZListView::enterPressed, this, &CreateDialog::create);
    connect(m_loaderView, &Tui::ZListView::enterPressed, this, &CreateDialog::create);
    connect(cancelButton, &Tui::ZButton::clicked, this, &CreateDialog::reject);

    m_versionModel->setStringList({ tr("Loading versions…") });
    MetaVersions::load(m_list, this, [this](const QString& error) {
        if (!error.isEmpty()) {
            m_versionModel->setStringList({ tr("Couldn't load the versions:"), error });
            return;
        }
        refilter();
        if (m_instance) {
            selectCurrent();
        }
    });
    m_versions->setFocus();
}

Meta::Version::Ptr CreateDialog::selectedVersion() const
{
    const int row = m_versions->currentIndex().row();
    return row >= 0 && row < static_cast<int>(m_shown.size()) ? m_shown[row] : nullptr;
}

std::optional<ModLoaderType> CreateDialog::selectedLoader() const
{
    const int row = m_loaderView->currentIndex().row();
    return row >= 0 && row < static_cast<int>(m_loaders.size()) ? m_loaders[row] : std::nullopt;
}

void CreateDialog::refilter()
{
    const auto keep = selectedVersion();
    const bool snapshots = m_snapshots->checkState() == Qt::Checked;
    QStringList entries;
    m_shown.clear();
    for (const auto& version : m_list->versions()) {
        const bool release = version->type() == "release";
        if ((release || snapshots) && version->descriptor().contains(m_filter->text(), Qt::CaseInsensitive)) {
            m_shown.push_back(version);
            entries << (release ? version->descriptor() : QString("%1  (%2)").arg(version->descriptor(), version->type()));
        }
    }
    m_versionModel->setStringList(entries);
    const auto it = std::ranges::find(m_shown, keep);
    m_versions->setCurrentIndex(m_versionModel->index(it == m_shown.end() ? 0 : static_cast<int>(it - m_shown.begin())));
    versionChanged();
}

void CreateDialog::versionChanged()
{
    const auto version = selectedVersion();
    const auto keep = selectedLoader();
    m_loaders = { std::nullopt };
    QStringList entries{ tr("None (vanilla)") };
    if (version) {
        for (const auto loader : MetaVersions::loadersFor(version->descriptor())) {
            m_loaders.emplace_back(loader);
            entries << loader.displayName();
        }
    }
    if (entries != m_loaderModel->stringList()) {
        m_loaderModel->setStringList(entries);
        const auto it = std::ranges::find(m_loaders, keep);
        m_loaderView->setCurrentIndex(m_loaderModel->index(it == m_loaders.end() ? 0 : static_cast<int>(it - m_loaders.begin())));
    }
    suggestName();

    const QString name = version ? version->descriptor() : QString();
    const auto* image = version ? m_art->image(name) : nullptr;
    if (!m_artIds.contains(name)) {
        m_artIds.insert(name, static_cast<std::uint32_t>(m_artIds.size() + 1));
    }
    m_image->setImage(image, m_artIds.value(name), !version || m_art->missing(name) ? tr("No picture") : tr("Loading picture…"));
}

void CreateDialog::selectCurrent()
{
    auto* profile = m_instance->getPackProfile();
    const QString minecraft = profile->getComponentVersion("net.minecraft");
    if (auto version = m_list->getVersion(minecraft); version && version->type() != "release") {
        m_snapshots->setCheckState(Qt::Checked);
    }
    if (const auto it = std::ranges::find_if(m_shown, [&](const auto& v) { return v->descriptor() == minecraft; }); it != m_shown.end()) {
        m_versions->setCurrentIndex(m_versionModel->index(static_cast<int>(it - m_shown.begin())));
    }
    for (std::size_t i = 1; i < m_loaders.size(); ++i) {
        if (profile->getComponent(*m_loaders[i]->componentId())) {
            m_loaderView->setCurrentIndex(m_loaderModel->index(static_cast<int>(i)));
        }
    }
}

void CreateDialog::finish(const Meta::Version::Ptr& version, const QString& loaderUid, const Meta::Version::Ptr& loaderVersion)
{
    if (m_instance) {
        auto* profile = m_instance->getPackProfile();
        profile->setComponentVersion("net.minecraft", version->descriptor(), true);
        for (const auto loader : ModLoaderType::all()) {
            if (const auto uid = loader.componentId(); uid && *uid != loaderUid && profile->getComponent(*uid)) {
                profile->remove(*uid);
            }
        }
        if (loaderVersion) {
            profile->setComponentVersion(loaderUid, loaderVersion->descriptor());
        }
        profile->resolve(Net::Mode::Online);
        profile->saveNow();
        m_done(m_instance->name());
        close();
        return;
    }
    const QString name = m_name->text().trimmed();
    auto* task = loaderVersion ? new VanillaCreationTask(version, loaderUid, loaderVersion) : new VanillaCreationTask(version);
    task->setName(name);
    LogView::runInDialog(parentWidget(), tr("Creating %1").arg(name), APPLICATION->instances()->wrapInstanceTask(task),
                         [done = m_done, name](bool ok) {
                             if (ok) {
                                 done(name);
                             }
                         });
    close();
}

void CreateDialog::suggestName()
{
    const auto version = selectedVersion();
    const auto loader = selectedLoader();
    const QString suggestion = !version ? QString() : loader ? QString("%1 %2").arg(version->descriptor(), loader->displayName()) : version->descriptor();
    // only replace the name if the user didn't type one
    if (m_name->text().isEmpty() || m_name->text() == m_suggested) {
        m_name->setText(suggestion);
    }
    m_suggested = suggestion;
}

void CreateDialog::create()
{
    const auto version = selectedVersion();
    const auto loader = selectedLoader();
    if (!version || (!m_instance && m_name->text().trimmed().isEmpty())) {
        return;
    }
    if (!loader) {
        finish(version, {}, nullptr);
        return;
    }
    const QString uid = *loader->componentId();
    auto list = APPLICATION->metadataIndex()->get(uid);
    setEnabled(false);
    MetaVersions::load(list, this, [this, list, version, uid, loaderName = loader->displayName()](const QString& error) {
        setEnabled(true);
        const auto loaderVersion = error.isEmpty() ? MetaVersions::pickLoaderVersion(list, version->descriptor()) : nullptr;
        if (!loaderVersion) {
            setWindowTitle(error.isEmpty() ? tr("There is no %1 for Minecraft %2").arg(loaderName, version->descriptor()) : error);
            return;
        }
        finish(version, uid, loaderVersion);
    });
}
