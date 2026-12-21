// SPDX-License-Identifier: GPL-3.0-only
#include <array>

#include "meta/Meta.h"
#include "tui/View.h"
#include "tui/App.h"
#include "tui/JobView.h"
#include "tui/ResourcePage.h"
#include "tui/VersionPicker.h"
#include "tui/Views.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

/// Changes the instance's Minecraft version and loader (the loader at its recommended version), then resolves.
core::Status applyVersions(instances::Instance& instance, const VersionPicker::Choice& choice, core::Job& job)
{
    auto profile = instance.profile();
    if (!profile) {
        return core::fail(profile.error());
    }
    profile->setComponent("net.minecraft", choice.minecraftVersion);
    for (const auto& loader : meta::loaders()) {
        if (loader.uid != choice.loaderUid) {
            profile->removeComponent(loader.uid);
        }
    }
    if (!choice.loaderUid.empty()) {
        auto version = meta::pickLoaderVersion(choice.loaderUid, choice.minecraftVersion, job);
        if (!version) {
            return core::fail(version.error());
        }
        profile->setComponent(choice.loaderUid, *version);
    }
    return profile->resolve(job);
}

class EditView : public View {
   public:
    EditView(std::shared_ptr<instances::Instance> instance, std::function<void()> changed)
        : m_instance(std::move(instance)), m_changed(std::move(changed))
    {}

    void build()
    {
        for (auto kind : { content::Kind::Mod, content::Kind::ResourcePack, content::Kind::ShaderPack }) {
            auto page = Make<ResourcePage>(m_instance, kind);
            page->reload();
            m_pages.push_back(page);
        }
        m_pages.push_back(settingsPage(m_instance));
        VersionPicker::Choice current;
        if (auto profile = m_instance->profile()) {
            current.minecraftVersion = profile->minecraftVersion();
            for (const auto& loader : meta::loaders()) {
                if (!profile->version(loader.uid).empty()) {
                    current.loaderUid = loader.uid;
                }
            }
        }
        auto weak = weak_from_this();
        auto picker = Make<VersionPicker>("Version", false, current, [weak](const VersionPicker::Choice& choice) {
            auto self = std::static_pointer_cast<EditView>(weak.lock());
            if (!self) {
                return;
            }
            auto instance = self->m_instance;
            App::get().push(jobView("Changing the version of " + instance->name(),
                                    [instance, choice](core::Job& job) { return applyVersions(*instance, choice, job); },
                                    [changed = self->m_changed](const core::Status&) { changed(); }));
        });
        picker->load();
        m_pages.push_back(picker);
        for (auto& page : m_pages) {
            Add(page);
        }
        SetActiveChild(m_pages[0]);
    }

    Element OnRender() override
    {
        static const std::array<std::string, 5> s_names = { "Mods", "Resource packs", "Shader packs", "Settings", "Version" };
        Elements tabs;
        for (std::size_t i = 0; i < s_names.size(); ++i) {
            tabs.push_back(text(" " + std::to_string(i + 1) + " " + s_names[i] + " ") | (static_cast<int>(i) == m_page ? inverted : nothing));
        }
        KeyHints keys = { { "←→/1-5", "page" } };
        if (m_page < 3) {
            for (const auto& key : ResourcePage::keys()) {
                keys.push_back(key);
            }
            keys.push_back({ "Esc", "back" });
        }
        // the settings and version pages draw their own key hints
        Elements parts = { header("Edit: " + m_instance->name()), hbox(std::move(tabs)), separator(), m_pages[static_cast<std::size_t>(m_page)]->Render() | flex };
        if (m_page < 3) {
            parts.push_back(separator());
            parts.push_back(footer(keys));
        }
        return vbox(std::move(parts));
    }

    bool OnEvent(Event event) override
    {
        int page = m_page;
        if (event == Event::ArrowLeft) {
            page = (m_page + 4) % 5;
        } else if (event == Event::ArrowRight) {
            page = (m_page + 1) % 5;
        } else if (event.is_character() && event.character().size() == 1 && event.character()[0] >= '1' && event.character()[0] <= '5' && m_page != 4) {
            page = event.character()[0] - '1';
        } else if (m_page < 3 && (event == Event::Escape || isKey(event, "q"))) {
            App::get().pop();
            m_changed();
            return true;
        } else {
            return m_pages[static_cast<std::size_t>(m_page)]->OnEvent(event);
        }
        m_page = page;
        SetActiveChild(m_pages[static_cast<std::size_t>(m_page)]);
        return true;
    }

    bool Focusable() const override { return true; }

   private:
    std::shared_ptr<instances::Instance> m_instance;
    std::function<void()> m_changed;
    std::vector<Component> m_pages;
    int m_page = 0;
};

}  // namespace

Component editView(std::shared_ptr<instances::Instance> instance, std::function<void()> changed)
{
    auto view = Make<EditView>(std::move(instance), std::move(changed));
    view->build();
    return view;
}

}  // namespace tui
