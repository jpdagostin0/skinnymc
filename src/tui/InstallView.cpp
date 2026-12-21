// SPDX-License-Identifier: GPL-3.0-only
#include <vector>

#include "content/Import.h"
#include "content/Platforms.h"
#include "tui/View.h"
#include "tui/App.h"
#include "tui/IconList.h"
#include "tui/ImageCache.h"
#include "tui/JobView.h"
#include "tui/ResourcePage.h"
#include "tui/Views.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

class InstallView : public View {
   public:
    InstallView(std::shared_ptr<instances::Instance> instance, content::Kind kind, std::function<void()> changed)
        : m_instance(std::move(instance)), m_kind(kind), m_changed(std::move(changed))
    {
        InputOption option;
        option.multiline = false;
        option.placeholder = "search";
        m_input = Input(&m_query, option);
        Add(m_input);
        if (m_instance) {
            if (auto profile = m_instance->profile()) {
                m_minecraftVersion = profile->minecraftVersion();
                m_loaders = profile->loaders();
            }
        }
    }

    Element OnRender() override
    {
        std::string target = m_instance ? " for " + m_instance->name() : std::string();
        if (!m_minecraftVersion.empty()) {
            target += " (" + m_minecraftVersion + ")";
        }
        Elements providers;
        for (auto provider : { content::Provider::Modrinth, content::Provider::CurseForge }) {
            if (provider == content::Provider::CurseForge && !content::curseForgeAvailable()) {
                continue;
            }
            providers.push_back(text(" " + content::providerName(provider) + " ") | (provider == m_provider ? inverted : dim));
        }
        const std::string empty = m_searching ? "Searching…" : (m_message.empty() ? "Type and press Enter to search." : m_message);
        return vbox({ header("Install " + kindName(m_kind) + target), separator(),
                      hbox({ text(" Search: "), m_input->Render() | (m_focusResults ? underlined : inverted) | flex, text(" "), hbox(std::move(providers)) }),
                      separator(), m_results.render(m_focusResults, empty) | flex, separator(),
                      footer({ { "Enter", m_focusResults ? "install" : "search" }, { "Tab", "results/search" }, { "F2", "provider" }, { "Esc", "back" } },
                             m_focusResults && !m_message.empty() ? m_message : std::string()) });
    }

    bool OnEvent(Event event) override
    {
        if (event == Event::Escape) {
            App::get().pop();
            m_changed();
            return true;
        }
        if (event == Event::Tab || event == Event::TabReverse) {
            m_focusResults = !m_focusResults && !m_projects.empty();
            return true;
        }
        if (event == Event::F2) {
            m_provider = m_provider == content::Provider::Modrinth && content::curseForgeAvailable() ? content::Provider::CurseForge
                                                                                                      : content::Provider::Modrinth;
            search();
            return true;
        }
        if (!m_focusResults) {
            if (event == Event::Return) {
                search();
                return true;
            }
            if (event == Event::ArrowDown && !m_projects.empty()) {
                m_focusResults = true;
                return true;
            }
            return m_input->OnEvent(event);
        }
        if (event == Event::ArrowUp && m_results.current() == 0) {
            m_focusResults = false;
            return true;
        }
        if (m_results.handle(event)) {
            return true;
        }
        if (event == Event::Return && static_cast<std::size_t>(m_results.current()) < m_projects.size()) {
            install(m_projects[static_cast<std::size_t>(m_results.current())]);
            return true;
        }
        return false;
    }

    bool Focusable() const override { return true; }

   private:
    void search()
    {
        m_searching = true;
        m_message.clear();
        content::SearchQuery query{ m_provider, m_kind, m_query, m_minecraftVersion, {}, 0, 25 };
        if (m_kind == content::Kind::Mod) {
            query.loaders = m_loaders;
        }
        const int serial = ++m_serial;
        auto weak = weak_from_this();
        App::get().spawn([weak, query, serial](std::stop_token stop) {
            core::Job job({}, stop);
            auto projects = content::search(query, job);
            App::get().post([weak, projects = std::move(projects), serial]() mutable {
                auto self = std::static_pointer_cast<InstallView>(weak.lock());
                // an older search finishing late doesn't replace a newer one
                if (!self || serial != self->m_serial) {
                    return;
                }
                self->m_searching = false;
                if (!projects) {
                    self->m_message = projects.error();
                    self->setProjects({});
                    return;
                }
                if (projects->empty()) {
                    self->m_message = "Nothing found.";
                }
                self->setProjects(std::move(*projects));
            });
        });
    }

    void setProjects(std::vector<content::Project> projects)
    {
        m_projects = std::move(projects);
        std::vector<IconItem> items;
        for (const auto& project : m_projects) {
            std::function<const Picture*()> icon;
            if (!project.iconUrl.empty()) {
                icon = [url = project.iconUrl] { return ImageCache::get().fromUrl(url, 64); };
            }
            items.push_back({ std::move(icon), project.name, project.summary, std::nullopt });
        }
        m_results.setItems(std::move(items));
        m_results.setCurrent(0);
        m_focusResults = !m_projects.empty();
    }

    void install(const content::Project& project)
    {
        auto instance = m_instance;
        const auto kind = m_kind;
        App::get().push(jobView("Installing " + project.name, [instance, kind, project](core::Job& job) -> core::Status {
            if (kind == content::Kind::Modpack) {
                auto versions = content::versions(project.provider, project.id, kind, {}, {}, job);
                if (!versions) {
                    return core::fail(versions.error());
                }
                if (versions->empty()) {
                    return core::fail(project.name + " has no files to install.");
                }
                auto created = content::installModpack(project, versions->front(), job);
                if (!created) {
                    return core::fail(created.error());
                }
                job.info("Installed as " + (*created)->name() + ".");
                return {};
            }
            return content::install(*instance, project, kind, job);
        }));
    }

    std::shared_ptr<instances::Instance> m_instance;
    content::Kind m_kind;
    std::function<void()> m_changed;
    std::string m_minecraftVersion;
    std::vector<std::string> m_loaders;
    content::Provider m_provider = content::Provider::Modrinth;
    std::string m_query;
    Component m_input;
    IconList m_results;
    std::vector<content::Project> m_projects;
    bool m_focusResults = false;
    bool m_searching = false;
    int m_serial = 0;
    std::string m_message;
};

}  // namespace

Component installView(std::shared_ptr<instances::Instance> instance, content::Kind kind, std::function<void()> changed)
{
    return Make<InstallView>(std::move(instance), kind, std::move(changed));
}

}  // namespace tui
