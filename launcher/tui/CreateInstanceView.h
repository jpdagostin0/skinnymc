// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>
#include <QUuid>
#include <QObject>
#include <QString>

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/screen/box.hpp>

#include "meta/Version.h"
#include "meta/VersionList.h"
#include "minecraft/ModLoaderType.h"
#include "tasks/Task.h"
#include "tui/TerminalImage.h"

class VersionArt;

/// The "new instance" dialog of the terminal interface: Minecraft version (with its key art), mod loader, name.
class CreateInstanceView : public QObject {
    Q_OBJECT
   public:
    struct Art {
        std::uint32_t id;
        const TerminalImage::Image* image;
        ftxui::Box box;
    };

    /// \a redraw asks for a new frame; \a notify shows a message under the instance list.
    CreateInstanceView(std::function<void()> redraw, std::function<void(const QString&)> notify, QObject* parent = nullptr);
    ~CreateInstanceView() override;

    void open();
    bool* shown() { return &m_shown; }
    ftxui::Component component() { return m_component; }

    /// Handles keys while the dialog is shown; false lets the focused list or text field have the event.
    bool onEvent(const ftxui::Event& event);

    /// The picture to place with the kitty graphics protocol, if one is on screen.
    std::optional<Art> kittyArt();

   signals:
    void created(const QString& name);

   private:
    enum Step : std::uint8_t { Versions, Loaders, Name, Busy };

    void loadMinecraftVersions();
    void filterVersions();
    void chooseVersion();
    void chooseLoader();
    void create();
    void close();

    ftxui::Element renderVersions(ftxui::Element menu);
    ftxui::Element renderArt();
    void setStatus(const QString& text);
    void log(const QString& line, const QUuid& step = {});

    std::function<void()> m_redraw;
    std::function<void(const QString&)> m_notify;
    VersionArt* m_art;
    bool m_kitty;

    bool m_shown = false;
    int m_step = Versions;
    ftxui::Component m_component;

    Meta::VersionList::Ptr m_minecraftList;
    Task::Ptr m_loadTask;
    bool m_loading = false;
    bool m_snapshots = false;
    std::string m_filter;
    std::vector<Meta::Version::Ptr> m_versions;
    std::vector<std::string> m_versionEntries;
    int m_versionSelected = 0;

    std::vector<std::optional<ModLoaderType>> m_loaders;
    std::vector<std::string> m_loaderEntries;
    int m_loaderSelected = 0;

    Meta::Version::Ptr m_minecraft;
    Meta::Version::Ptr m_loaderVersion;
    QString m_loaderUid;
    std::string m_name;

    std::string m_status;
    float m_progress = -1;
    struct LogLine {
        QUuid step;
        std::string text;
    };
    std::deque<LogLine> m_log;
    QHash<QUuid, QString> m_stepText;
    Task* m_createTask = nullptr;

    ftxui::Box m_artBox;
    int m_artColumns = 36;
    int m_artRows = 18;
    QHash<QString, std::uint32_t> m_artIds;
};
