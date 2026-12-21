// SPDX-License-Identifier: GPL-3.0-only
#include "tui/ResourcePage.h"

#include "tui/App.h"
#include "tui/Dialogs.h"
#include "tui/ImageCache.h"
#include "tui/Views.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

std::string kindName(content::Kind kind)
{
    switch (kind) {
        case content::Kind::Mod: return "Mods";
        case content::Kind::ResourcePack: return "Resource packs";
        case content::Kind::ShaderPack: return "Shader packs";
        case content::Kind::Modpack: return "Modpacks";
    }
    return {};
}

ResourcePage::ResourcePage(std::shared_ptr<instances::Instance> instance, content::Kind kind) : m_instance(std::move(instance)), m_kind(kind) {}

const std::vector<std::pair<std::string, std::string>>& ResourcePage::keys()
{
    static const std::vector<std::pair<std::string, std::string>> s_keys = { { "Enter/Space", "toggle" }, { "i", "install" }, { "Del", "remove" },
                                                                             { "F5", "rescan" } };
    return s_keys;
}

void ResourcePage::reload()
{
    auto weak = weak_from_this();
    App::get().spawn([weak, instance = m_instance, kind = m_kind](std::stop_token) {
        auto resources = content::scan(*instance, kind);
        App::get().post([weak, resources = std::move(resources)]() mutable {
            auto self = std::static_pointer_cast<ResourcePage>(weak.lock());
            if (!self) {
                return;
            }
            if (resources) {
                self->setResources(std::move(*resources));
            } else {
                self->m_loaded = true;
                self->m_message = resources.error();
            }
        });
    });
}

void ResourcePage::setResources(std::vector<content::LocalResource> resources)
{
    m_loaded = true;
    m_resources = std::move(resources);
    std::vector<IconItem> items;
    for (const auto& resource : m_resources) {
        std::function<const Picture*()> icon;
        if (!resource.iconEntry.empty()) {
            icon = [resource] {
                return ImageCache::get().fromData(resource.file.string() + "#" + resource.iconEntry, [resource] { return content::iconData(resource); }, 64);
            };
        }
        std::string detail = resource.version.empty() ? resource.file.filename().string() : resource.version + " · " + resource.file.filename().string();
        items.push_back({ std::move(icon), resource.name, std::move(detail), resource.enabled });
    }
    m_list.setItems(std::move(items));
}

Element ResourcePage::OnRender()
{
    const std::string empty = m_loaded ? "Nothing here yet. Press i to install something." : "Loading…";
    Elements parts = { m_list.render(Focused(), empty) | flex };
    if (!m_message.empty()) {
        parts.push_back(paragraph(" " + m_message) | color(Color::Red));
    }
    return vbox(std::move(parts)) | flex;
}

bool ResourcePage::OnEvent(Event event)
{
    if (m_list.handle(event)) {
        return true;
    }
    const auto index = static_cast<std::size_t>(m_list.current());
    const bool any = index < m_resources.size();
    if ((event == Event::Return || isKey(event, " ")) && any) {
        auto& resource = m_resources[index];
        if (auto status = content::setEnabled(resource, !resource.enabled); !status) {
            m_message = status.error();
        } else {
            m_message.clear();
            m_list.items()[index].checked = resource.enabled;
        }
    } else if (isKey(event, "i")) {
        auto weak = weak_from_this();
        App::get().push(installView(m_instance, m_kind, [weak] {
            if (auto self = std::static_pointer_cast<ResourcePage>(weak.lock())) {
                self->reload();
            }
        }));
    } else if ((event == Event::Delete || isKey(event, "d")) && any) {
        const auto resource = m_resources[index];
        auto weak = weak_from_this();
        App::get().push(confirmView("Remove " + resource.name, "Delete " + resource.file.filename().string() + "?", [weak, resource] {
            auto self = std::static_pointer_cast<ResourcePage>(weak.lock());
            if (!self) {
                return;
            }
            if (auto status = content::remove(*self->m_instance, resource); !status) {
                self->m_message = status.error();
            }
            self->reload();
        }));
    } else if (event == Event::F5) {
        reload();
    } else {
        return false;
    }
    return true;
}

}  // namespace tui
