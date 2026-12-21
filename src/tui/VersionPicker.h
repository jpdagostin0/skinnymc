// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/screen/box.hpp>

#include "meta/Meta.h"
#include "tui/View.h"

namespace tui {

/// The Minecraft version + loader form used for new instances and for changing an instance's versions:
/// a list of releases (s shows snapshots too) with the version's key art beside it, the loaders that have
/// builds for that version, and (for new instances) a name. Tab moves between the parts.
class VersionPicker : public View {
   public:
    struct Choice {
        std::string minecraftVersion;
        std::string loaderUid;  ///< empty: none
        std::string name;
    };

    /// \a withName: show the name field (new instances). \a current: preselected version and loader.
    VersionPicker(std::string title, bool withName, Choice current, std::function<void(const Choice&)> submit);

    /// Loads the version lists on a worker.
    void load();
    /// The lists, as load() would set them (also for tests).
    void setVersions(std::vector<meta::VersionEntry> minecraft, std::map<std::string, std::vector<meta::VersionEntry>> loaders);
    void setError(std::string error) { m_error = std::move(error); }

    ftxui::Element OnRender() override;
    bool OnEvent(ftxui::Event event) override;
    bool Focusable() const override { return true; }

   private:
    std::vector<const meta::VersionEntry*> shownVersions() const;
    std::vector<std::string> availableLoaders(const std::string& version) const;  ///< "" = none, then loader uids
    std::string currentVersion() const;
    std::string currentLoader() const;
    void updateName();
    void submit();

    std::string m_title;
    bool m_withName;
    Choice m_initial;
    std::function<void(const Choice&)> m_submit;

    bool m_loaded = false;
    std::string m_error;
    std::vector<meta::VersionEntry> m_minecraft;
    std::map<std::string, std::vector<meta::VersionEntry>> m_loaders;
    bool m_snapshots = false;
    int m_version = 0;
    int m_loader = 0;
    int m_focus = 0;  ///< 0 versions, 1 loaders, 2 name, 3 button
    std::string m_name;
    bool m_nameEdited = false;
    int m_nameCursor = 0;
    ftxui::Component m_nameInput;
    ftxui::Box m_versionBox;
};

}  // namespace tui
