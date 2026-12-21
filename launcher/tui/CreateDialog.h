// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>

#include <functional>
#include <optional>
#include <vector>

#include <Tui/ZCheckBox.h>
#include <Tui/ZDialog.h>
#include <Tui/ZInputBox.h>
#include <Tui/ZListView.h>

#include "meta/Version.h"
#include "meta/VersionList.h"
#include "minecraft/ModLoaderType.h"

class ImageView;
class QStringListModel;
class VersionArt;

class MinecraftInstance;

/// "New instance": a Minecraft version (with its key art), a mod loader and a name. With an instance, it changes
/// that instance's Minecraft version and loader instead.
class CreateDialog : public Tui::ZDialog {
   public:
    /// \a done gets the instance's name once it is created or changed.
    CreateDialog(Tui::ZWidget* parent, std::function<void(const QString& name)> done, MinecraftInstance* instance = nullptr);

   private:
    void refilter();
    void versionChanged();
    void suggestName();
    void create();
    void selectCurrent();
    void finish(const Meta::Version::Ptr& version, const QString& loaderUid, const Meta::Version::Ptr& loaderVersion);
    Meta::Version::Ptr selectedVersion() const;
    std::optional<ModLoaderType> selectedLoader() const;

    std::function<void(const QString&)> m_done;
    MinecraftInstance* m_instance;
    Meta::VersionList::Ptr m_list;
    std::vector<Meta::Version::Ptr> m_shown;
    std::vector<std::optional<ModLoaderType>> m_loaders;
    QString m_suggested;
    QHash<QString, std::uint32_t> m_artIds;

    VersionArt* m_art;
    QStringListModel* m_versionModel;
    QStringListModel* m_loaderModel;
    Tui::ZInputBox* m_filter;
    Tui::ZCheckBox* m_snapshots;
    Tui::ZListView* m_versions;
    Tui::ZListView* m_loaderView;
    Tui::ZInputBox* m_name;
    ImageView* m_image;
};
