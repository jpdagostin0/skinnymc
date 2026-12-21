// SPDX-License-Identifier: GPL-3.0-only
#include "tui/InstanceDialog.h"

#include <QItemSelectionModel>
#include <QStringListModel>

#include <Tui/ZButton.h>
#include <Tui/ZInputBox.h>
#include <Tui/ZTextLine.h>
#include <Tui/ZVBoxLayout.h>

#include "Application.h"
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/mod/ModFolderModel.h"
#include "minecraft/mod/ResourcePackFolderModel.h"
#include "minecraft/mod/ShaderPackFolderModel.h"
#include "settings/SettingsObject.h"
#include "tui/CreateDialog.h"
#include "tui/InstallDialog.h"
#include "tui/Widgets.h"

using Widgets::label;
using Widgets::row;

namespace {

/// The files in one of the instance's resource folders: Enter enables/disables, Install… downloads more, Delete removes.
/// One page serves all folders (hidden pages would still claim their Alt shortcuts).
class ResourcePage : public Tui::ZWidget {
   public:
    ResourcePage(Tui::ZWidget* parent, MinecraftInstance* instance)
        : Tui::ZWidget(parent), m_entries(new QStringListModel(this)), m_list(new Tui::ZListView(this))
    {
        setSizePolicyH(Tui::SizePolicy::Expanding);
        setSizePolicyV(Tui::SizePolicy::Expanding);
        m_list->setModel(m_entries);
        auto* install = new Tui::ZButton(Tui::withMarkup, tr("Ins<m>t</m>all…"), this);
        auto* remove = new Tui::ZButton(Tui::withMarkup, tr("<m>D</m>elete"), this);
        auto* layout = new Tui::ZVBoxLayout();
        layout->setSpacing(1);
        layout->addWidget(m_list);
        layout->add(row({ new Tui::ZTextLine(tr("Enter turns on/off"), this), install, remove }));
        setLayout(layout);

        connect(m_list, &Tui::ZListView::enterPressed, this, [this](int row) {
            m_model->setResourceEnabled({ m_model->index(row) }, EnableAction::TOGGLE);
        });
        connect(remove, &Tui::ZButton::clicked, this, [this] {
            const int row = m_list->currentIndex().row();
            if (row < 0 || row >= m_model->size()) {
                return;
            }
            Widgets::confirm(this, tr("Delete"), tr("Delete %1?").arg(m_model->at(row).fileinfo().fileName()),
                             [this, row] { m_model->deleteResources({ m_model->index(row) }); });
        });
        connect(install, &Tui::ZButton::clicked, this, [this, instance] { new InstallDialog(Widgets::root(this), instance, m_model, m_type); });
    }
    ~ResourcePage() override { setFolder(nullptr, {}); }

    void setFolder(ResourceFolderModel* model, ModPlatform::ResourceType type)
    {
        if (m_model) {
            m_model->stopWatching();
            disconnect(m_model, nullptr, this, nullptr);
        }
        m_model = model;
        m_type = type;
        if (!model) {
            return;
        }
        connect(model, &QAbstractItemModel::modelReset, this, [this] { refresh(); });
        connect(model, &QAbstractItemModel::layoutChanged, this, [this] { refresh(); });
        connect(model, &QAbstractItemModel::rowsInserted, this, [this] { refresh(); });
        connect(model, &QAbstractItemModel::rowsRemoved, this, [this] { refresh(); });
        connect(model, &QAbstractItemModel::dataChanged, this, [this] { refresh(); });
        model->startWatching();
        model->update();
        refresh();
    }

   private:
    void refresh()
    {
        QStringList entries;
        for (int i = 0; i < m_model->size(); ++i) {
            const auto& resource = m_model->at(i);
            const QString version = resource.version().isEmpty() ? QString() : "  " + resource.version();
            entries << QString("[%1] %2%3").arg(resource.enabled() ? "x" : " ", resource.name(), version);
        }
        const int current = m_list->currentIndex().row();
        m_entries->setStringList(entries.isEmpty() ? QStringList{ tr("Nothing here yet. Install… downloads from Modrinth or CurseForge.") }
                                                   : entries);
        m_list->setCurrentIndex(m_entries->index(std::clamp(current, 0, static_cast<int>(entries.size()) - 1)));
    }

    ResourceFolderModel* m_model = nullptr;
    ModPlatform::ResourceType m_type{};
    QStringListModel* m_entries;
    Tui::ZListView* m_list;
};

}  // namespace

InstanceDialog::InstanceDialog(Tui::ZWidget* parent, MinecraftInstance* instance, std::function<void()> changed)
    : Tui::ZDialog(parent), m_instance(instance), m_changed(std::move(changed)), m_pages(new Tui::ZListView(this))
{
    Widgets::setupDialog(this, instance->name());
    setOptions(CloseOption | DeleteOnClose);
    setGeometry(parent->geometry().adjusted(2, 1, -2, -1));

    m_pages->setItems({ tr("Mods"), tr("Resource packs"), tr("Shader packs"), tr("Settings") });
    m_pages->setFixedSize(16, 6);
    m_pages->setSizePolicyH(Tui::SizePolicy::Fixed);
    auto* resources = new ResourcePage(this, instance);
    m_pageWidgets = { resources, settingsPage() };
    auto* pages = new Tui::ZVBoxLayout();
    pages->addWidget(m_pages);
    pages->addStretch();
    auto* layout = new Tui::ZHBoxLayout();
    layout->setSpacing(2);
    layout->add(pages);
    for (auto* page : m_pageWidgets) {
        layout->addWidget(page);
    }
    setLayout(layout);

    auto current = [this] { return m_pageWidgets[std::min<std::size_t>(m_pages->currentIndex().row(), 1)]; };
    auto show = [this, resources, instance, current] {
        const int row = m_pages->currentIndex().row();
        if (row == 0) {
            resources->setFolder(instance->loaderModList(), ModPlatform::ResourceType::Mod);
        } else if (row == 1) {
            resources->setFolder(instance->resourcePackList(), ModPlatform::ResourceType::ResourcePack);
        } else if (row == 2) {
            resources->setFolder(instance->shaderPackList(), ModPlatform::ResourceType::ShaderPack);
        }
        for (auto* page : m_pageWidgets) {
            page->setVisible(page == current());
        }
    };
    connect(m_pages->selectionModel(), &QItemSelectionModel::currentChanged, this, show);
    connect(m_pages, &Tui::ZListView::enterPressed, this, [current] { current()->placeFocus()->setFocus(); });
    show();
    m_pages->setFocus();
}

Tui::ZWidget* InstanceDialog::settingsPage()
{
    auto* page = new Tui::ZWidget(this);
    auto settings = m_instance->settings();
    auto overridden = [&settings](const char* flag, const char* key) { return settings->get(flag).toBool() ? settings->get(key).toString() : QString(); };
    auto* name = new Tui::ZInputBox(m_instance->name(), page);
    auto* minMemory = new Tui::ZInputBox(overridden("OverrideMemory", "MinMemAlloc"), page);
    auto* maxMemory = new Tui::ZInputBox(overridden("OverrideMemory", "MaxMemAlloc"), page);
    auto* java = new Tui::ZInputBox(overridden("OverrideJavaLocation", "JavaPath"), page);
    auto* jvmArgs = new Tui::ZInputBox(overridden("OverrideJavaArgs", "JvmArgs"), page);
    auto* save = new Tui::ZButton(Tui::withMarkup, tr("<m>S</m>ave"), page);
    auto* version = new Tui::ZButton(Tui::withMarkup, tr("Change <m>v</m>ersion…"), page);
    auto* remove = new Tui::ZButton(Tui::withMarkup, tr("Delete instance…"), page);

    auto* layout = new Tui::ZVBoxLayout();
    layout->setSpacing(1);
    layout->add(row({ label(page, tr("<m>N</m>ame           "), name), name }));
    layout->add(row({ label(page, tr("Memory <m>m</m>in MiB "), minMemory), minMemory }));
    layout->add(row({ label(page, tr("Memory ma<m>x</m> MiB "), maxMemory), maxMemory }));
    layout->add(row({ label(page, tr("<m>J</m>ava path      "), java), java }));
    layout->add(row({ label(page, tr("JVM ar<m>g</m>uments  "), jvmArgs), jvmArgs }));
    layout->addWidget(new Tui::ZTextLine(tr("Empty fields use the launcher's defaults."), page));
    layout->add(row({ save, version, remove }));
    layout->addStretch();
    page->setLayout(layout);

    connect(save, &Tui::ZButton::clicked, this, [this, settings, name, minMemory, maxMemory, java, jvmArgs] {
        if (!name->text().trimmed().isEmpty()) {
            m_instance->setName(name->text().trimmed());
        }
        settings->set("OverrideMemory", !minMemory->text().isEmpty() || !maxMemory->text().isEmpty());
        if (!minMemory->text().isEmpty()) {
            settings->set("MinMemAlloc", minMemory->text().toInt());
        }
        if (!maxMemory->text().isEmpty()) {
            settings->set("MaxMemAlloc", maxMemory->text().toInt());
        }
        settings->set("OverrideJavaLocation", !java->text().isEmpty());
        settings->set("JavaPath", java->text());
        settings->set("OverrideJavaArgs", !jvmArgs->text().isEmpty());
        settings->set("JvmArgs", jvmArgs->text());
        setWindowTitle(tr("%1 (saved)").arg(m_instance->name()));
        m_changed();
    });
    connect(version, &Tui::ZButton::clicked, this, [this] {
        new CreateDialog(parentWidget(), [changed = m_changed](const QString&) { changed(); }, m_instance);
    });
    connect(remove, &Tui::ZButton::clicked, this, [this] {
        Widgets::confirm(this, tr("Delete instance"), tr("Delete %1 and all its worlds?").arg(m_instance->name()), [this] {
            // close first: the dialog's pages watch the instance's folders
            const QString id = m_instance->id();
            auto changed = m_changed;
            close();
            APPLICATION->instances()->deleteInstance(id);
            changed();
        });
    });
    return page;
}
