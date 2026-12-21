// SPDX-License-Identifier: GPL-3.0-only
#include "tui/InstanceDialog.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <Tui/ZButton.h>
#include <Tui/ZEvent.h>
#include <Tui/ZInputBox.h>
#include <Tui/ZTextLine.h>
#include <Tui/ZVBoxLayout.h>

#include "Application.h"
#include "FileSystem.h"
#include "InstanceList.h"
#include "archive/ArchiveReader.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/mod/Mod.h"
#include "minecraft/mod/ModFolderModel.h"
#include "minecraft/mod/ResourcePack.h"
#include "minecraft/mod/ResourcePackFolderModel.h"
#include "minecraft/mod/ShaderPackFolderModel.h"
#include "settings/SettingsObject.h"
#include "tui/CreateDialog.h"
#include "tui/IconList.h"
#include "tui/ImageCache.h"
#include "tui/InstallDialog.h"
#include "tui/Widgets.h"

using Widgets::label;
using Widgets::row;

namespace {

/// A mod's icon from its jar, or a resource pack's pack.png.
const TerminalImage::Picture* iconOf(const Resource& resource)
{
    QString entry;
    if (const auto* mod = dynamic_cast<const Mod*>(&resource)) {
        entry = mod->details().icon_file;
    } else if (dynamic_cast<const ResourcePack*>(&resource)) {
        entry = "pack.png";
    }
    const QFileInfo file = resource.fileinfo();
    if (entry.isEmpty()) {
        return nullptr;
    }
    const QString key = QString("%1|%2|%3").arg(file.absoluteFilePath(), entry).arg(file.lastModified().toMSecsSinceEpoch());
    return ImageCache::instance()->fromFile(
        key,
        [path = file.absoluteFilePath(), isDir = file.isDir(), entry] {
            if (isDir) {
                QFile icon(FS::PathCombine(path, entry));
                return icon.open(QIODevice::ReadOnly) ? icon.readAll() : QByteArray();
            }
            return MMCZip::ArchiveReader(path).readFile(entry).value_or(QByteArray());
        },
        128);
}

/// The files in one of the instance's resource folders. One page serves all three folders.
class ResourcePage : public IconList {
   public:
    ResourcePage(Tui::ZWidget* parent, MinecraftInstance* instance) : IconList(parent)
    {
        auto toggle = [this] {
            if (const int row = current(); m_model && row < m_model->size()) {
                m_model->setResourceEnabled({ m_model->index(row) }, EnableAction::TOGGLE);
            }
        };
        auto remove = [this] {
            if (const int row = current(); m_model && row < m_model->size()) {
                Widgets::confirm(this, tr("Delete"), tr("Delete %1?").arg(m_model->at(row).fileinfo().fileName()),
                                 [this, row] { m_model->deleteResources({ m_model->index(row) }); });
            }
        };
        activated = [toggle](int) { toggle(); };
        connect(ImageCache::instance(), &ImageCache::loaded, this, [this] { refresh(); });
        onKey("Space", toggle);
        onKey("d", remove);
        onKey("Delete", remove);
        onKey("i", [this, instance] { new InstallDialog(Widgets::root(this), instance, m_model, m_type); });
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
        if (!m_model) {
            return;
        }
        QList<Item> items;
        for (int i = 0; i < m_model->size(); ++i) {
            const auto& resource = m_model->at(i);
            const QString detail = QStringList{ resource.version(), resource.fileinfo().fileName() }.filter(QRegularExpression(".")).join("  ·  ");
            items.append({ QString("[%1] %2").arg(resource.enabled() ? "x" : " ", resource.name()), iconOf(resource), detail });
        }
        if (items.isEmpty()) {
            items.append({ tr("Nothing here yet. Press i to install something.") });
        }
        setItems(items);
    }

   private:
    ResourceFolderModel* m_model = nullptr;
    ModPlatform::ResourceType m_type{};
};

}  // namespace

InstanceDialog::InstanceDialog(Tui::ZWidget* parent, MinecraftInstance* instance, std::function<void()> changed)
    : Tui::ZDialog(parent)
    , m_instance(instance)
    , m_changed(std::move(changed))
    , m_tabBar(new Tui::ZTextLine(this))
    , m_hint(new Tui::ZTextLine(this))
    , m_resources(new ResourcePage(this, instance))
    , m_settings(settingsPage())
{
    Widgets::setupDialog(this, instance->name());
    setOptions(CloseOption | DeleteOnClose);
    setGeometry(parent->geometry().adjusted(2, 1, -2, -1));
    auto* layout = new Tui::ZVBoxLayout();
    layout->setSpacing(1);
    layout->addWidget(m_tabBar);
    layout->addWidget(m_resources);
    layout->addWidget(m_settings);
    layout->addWidget(m_hint);
    setLayout(layout);
    for (int tab = 0; tab < 4; ++tab) {
        static_cast<IconList*>(m_resources)->onKey(QString::number(tab + 1), [this, tab] { showTab(tab); });
    }
    showTab(0);
}

void InstanceDialog::showTab(int tab)
{
    static const char* const s_names[] = { "Mods", "Resource packs", "Shader packs", "Settings" };
    m_tab = (tab + 4) % 4;
    QStringList names;
    for (int i = 0; i < 4; ++i) {
        const QString name = tr(s_names[i]);
        names << (i == m_tab ? QString("[ %1 ]").arg(name) : QString("  %1  ").arg(name));
    }
    m_tabBar->setText(names.join(" "));
    auto* resources = static_cast<ResourcePage*>(m_resources);
    if (m_tab == 0) {
        resources->setFolder(m_instance->loaderModList(), ModPlatform::ResourceType::Mod);
    } else if (m_tab == 1) {
        resources->setFolder(m_instance->resourcePackList(), ModPlatform::ResourceType::ResourcePack);
    } else if (m_tab == 2) {
        resources->setFolder(m_instance->shaderPackList(), ModPlatform::ResourceType::ShaderPack);
    }
    m_resources->setVisible(m_tab < 3);
    m_settings->setVisible(m_tab == 3);
    // on Settings start on the Save button, so ←/→ still switch tabs until Tab moves into the fields
    (m_tab < 3 ? m_resources : static_cast<Tui::ZWidget*>(m_settings->findChild<Tui::ZButton*>()))->setFocus();
    m_hint->setText(m_tab < 3 ? tr("←/→ tabs · i install · Space/Enter on/off · d delete · Esc close")
                              : tr("←/→ tabs · Tab moves between fields and buttons · Esc close"));
}

void InstanceDialog::keyEvent(Tui::ZKeyEvent* event)
{
    // keys the focused list or button didn't use
    if (event->key() == Tui::Key_Left || event->key() == Tui::Key_Right) {
        showTab(m_tab + (event->key() == Tui::Key_Left ? -1 : 1));
    } else if (event->modifiers() == 0 && event->text().size() == 1 && event->text()[0] >= '1' && event->text()[0] <= '4') {
        showTab(event->text()[0].unicode() - '1');
    } else {
        Tui::ZDialog::keyEvent(event);
    }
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
