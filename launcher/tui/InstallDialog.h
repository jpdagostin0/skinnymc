// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QList>

#include <Tui/ZCheckBox.h>
#include <Tui/ZDialog.h>
#include <Tui/ZInputBox.h>
#include <Tui/ZListView.h>

#include "modplatform/ModIndex.h"
#include "modplatform/ResourceAPI.h"
#include "modplatform/ResourceType.h"
#include "net/NetJob.h"

class MinecraftInstance;
class QStringListModel;
class ResourceFolderModel;

/// Searches Modrinth or CurseForge and installs the newest file that fits the instance (with a mod's dependencies).
class InstallDialog : public Tui::ZDialog {
   public:
    InstallDialog(Tui::ZWidget* parent, MinecraftInstance* instance, ResourceFolderModel* folder, ModPlatform::ResourceType type);

   private:
    void search();
    void install();
    void download(const ModPlatform::IndexedPack::Ptr& pack, const ModPlatform::IndexedVersion& version);
    const ResourceAPI& api() const;
    bool isMod() const { return m_type == ModPlatform::ResourceType::Mod; }

    MinecraftInstance* m_instance;
    ResourceFolderModel* m_folder;
    ModPlatform::ResourceType m_type;
    QString m_minecraft;
    QSet<ModLoaderType> m_loaders;

    Tui::ZInputBox* m_query;
    Tui::ZCheckBox* m_curseForge;
    Tui::ZListView* m_results;
    QStringListModel* m_entries;
    QList<ModPlatform::IndexedPack::Ptr> m_packs;
    Task::Ptr m_job;
};
