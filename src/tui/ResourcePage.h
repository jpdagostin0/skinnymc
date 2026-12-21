// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>
#include <string>
#include <vector>

#include <ftxui/component/component.hpp>

#include "content/Resources.h"
#include "instances/Instance.h"
#include "tui/View.h"
#include "tui/IconList.h"

namespace tui {

/// The mods, resource packs or shader packs of an instance: icon, name, "version · file name", [x] enabled.
/// Enter/space toggles, i installs from Modrinth/CurseForge, Delete removes, F5 rescans.
class ResourcePage : public View {
   public:
    ResourcePage(std::shared_ptr<instances::Instance> instance, content::Kind kind);

    /// Scans the folder on a worker.
    void reload();
    void setResources(std::vector<content::LocalResource> resources);

    ftxui::Element OnRender() override;
    bool OnEvent(ftxui::Event event) override;
    bool Focusable() const override { return true; }

    /// The keys of this page, for the footer.
    static const std::vector<std::pair<std::string, std::string>>& keys();

   private:
    std::shared_ptr<instances::Instance> m_instance;
    content::Kind m_kind;
    std::vector<content::LocalResource> m_resources;
    IconList m_list;
    bool m_loaded = false;
    std::string m_message;
};

/// "Mods", "Resource packs", "Shader packs", "Modpacks".
std::string kindName(content::Kind kind);

}  // namespace tui
