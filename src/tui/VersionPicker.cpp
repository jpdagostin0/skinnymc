// SPDX-License-Identifier: GPL-3.0-only
#include "tui/VersionPicker.h"

#include <algorithm>

#include "tui/App.h"
#include "tui/Describe.h"
#include "tui/Kitty.h"
#include "tui/VersionArt.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

constexpr const char* s_intermediary = "net.fabricmc.intermediary";

bool requiresMinecraft(const meta::VersionEntry& entry, const std::string& uid, const std::string& version)
{
    return std::ranges::any_of(entry.requirements, [&](const meta::Require& require) { return require.uid == uid && require.equals == version; });
}

}  // namespace

VersionPicker::VersionPicker(std::string title, bool withName, Choice current, std::function<void(const Choice&)> submit)
    : m_title(std::move(title)), m_withName(withName), m_initial(std::move(current)), m_submit(std::move(submit))
{
    InputOption option;
    option.multiline = false;
    option.on_change = [this] { m_nameEdited = true; };
    option.cursor_position = &m_nameCursor;
    m_nameInput = Input(&m_name, option);
    Add(m_nameInput);
}

void VersionPicker::load()
{
    auto weak = weak_from_this();
    App::get().spawn([weak](std::stop_token stop) {
        core::Job job({}, stop);
        auto minecraft = meta::versions("net.minecraft", job);
        std::map<std::string, std::vector<meta::VersionEntry>> loaders;
        if (minecraft) {
            for (const auto& loader : meta::loaders()) {
                if (auto list = meta::versions(loader.uid, job)) {
                    loaders[loader.uid] = std::move(*list);
                }
            }
            if (auto list = meta::versions(s_intermediary, job)) {
                loaders[s_intermediary] = std::move(*list);
            }
        }
        App::get().post([weak, minecraft = std::move(minecraft), loaders = std::move(loaders)]() mutable {
            auto self = std::static_pointer_cast<VersionPicker>(weak.lock());
            if (!self) {
                return;
            }
            if (!minecraft) {
                self->setError("Couldn't load the Minecraft versions: " + minecraft.error());
                return;
            }
            self->setVersions(std::move(*minecraft), std::move(loaders));
        });
    });
}

void VersionPicker::setVersions(std::vector<meta::VersionEntry> minecraft, std::map<std::string, std::vector<meta::VersionEntry>> loaders)
{
    m_minecraft = std::move(minecraft);
    m_loaders = std::move(loaders);
    m_loaded = true;
    m_error.clear();
    // an instance on a snapshot opens with snapshots shown
    const auto it = std::ranges::find_if(m_minecraft, [&](const auto& entry) { return entry.version == m_initial.minecraftVersion; });
    if (it != m_minecraft.end() && it->type != "release") {
        m_snapshots = true;
    }
    const auto shown = shownVersions();
    const auto pos = std::ranges::find_if(shown, [&](const auto* entry) { return entry->version == m_initial.minecraftVersion; });
    m_version = pos == shown.end() ? 0 : static_cast<int>(pos - shown.begin());
    const auto available = availableLoaders(currentVersion());
    const auto loader = std::ranges::find(available, m_initial.loaderUid);
    m_loader = loader == available.end() ? 0 : static_cast<int>(loader - available.begin());
    updateName();
}

std::vector<const meta::VersionEntry*> VersionPicker::shownVersions() const
{
    std::vector<const meta::VersionEntry*> shown;
    for (const auto& entry : m_minecraft) {
        if (m_snapshots || entry.type == "release" || entry.type.empty()) {
            shown.push_back(&entry);
        }
    }
    return shown;
}

std::vector<std::string> VersionPicker::availableLoaders(const std::string& version) const
{
    std::vector<std::string> available = { "" };
    if (version.empty()) {
        return available;
    }
    for (const auto& loader : meta::loaders()) {
        const auto it = m_loaders.find(loader.uid);
        if (it == m_loaders.end()) {
            continue;
        }
        bool fits = false;
        if (loader.uid == "net.fabricmc.fabric-loader" || loader.uid == "org.quiltmc.quilt-loader") {
            // Fabric and Quilt work on any version that has intermediary mappings
            const auto mappings = m_loaders.find(s_intermediary);
            fits = !it->second.empty() && mappings != m_loaders.end() &&
                   std::ranges::any_of(mappings->second, [&](const auto& entry) { return entry.version == version; });
        } else {
            fits = std::ranges::any_of(it->second, [&](const auto& entry) { return requiresMinecraft(entry, "net.minecraft", version); });
        }
        if (fits) {
            available.push_back(loader.uid);
        }
    }
    return available;
}

std::string VersionPicker::currentVersion() const
{
    const auto shown = shownVersions();
    return shown.empty() ? std::string() : shown[static_cast<std::size_t>(std::clamp(m_version, 0, static_cast<int>(shown.size()) - 1))]->version;
}

std::string VersionPicker::currentLoader() const
{
    const auto available = availableLoaders(currentVersion());
    return available[static_cast<std::size_t>(std::clamp(m_loader, 0, static_cast<int>(available.size()) - 1))];
}

void VersionPicker::updateName()
{
    if (m_nameEdited) {
        return;
    }
    const auto loader = currentLoader();
    m_name = currentVersion() + (loader.empty() ? "" : " " + loaderName(loader));
    m_nameCursor = static_cast<int>(m_name.size());
}

void VersionPicker::submit()
{
    if (currentVersion().empty()) {
        return;
    }
    Choice choice{ currentVersion(), currentLoader(), m_name.empty() ? currentVersion() : m_name };
    auto submit = m_submit;
    submit(choice);
}

Element VersionPicker::OnRender()
{
    Element body;
    if (!m_error.empty()) {
        body = paragraph(" " + m_error) | color(Color::Red) | flex;
    } else if (!m_loaded) {
        body = text(" Loading versions…") | dim | flex;
    } else {
        const auto shown = shownVersions();
        // the list's height is known only after it has been drawn once: until then draw it whole (the frame clips
        // it) and draw again right away with the real height
        const bool measured = m_versionBox.y_max > m_versionBox.y_min;
        if (!measured) {
            App::get().post([] { App::get().redraw(); });
        }
        const int height = measured ? m_versionBox.y_max - m_versionBox.y_min + 1 : static_cast<int>(shown.size());
        const int top = std::clamp(m_version - height / 2, 0, std::max(0, static_cast<int>(shown.size()) - height));
        Elements versions;
        for (int i = top; i < static_cast<int>(shown.size()) && i < top + height; ++i) {
            const auto* entry = shown[static_cast<std::size_t>(i)];
            versions.push_back(hbox({ text(" " + entry->version), filler(), text(entry->type == "release" ? "" : entry->type + " ") | dim }) |
                               highlight(i == m_version, m_focus == 0));
        }
        versions.push_back(filler());
        const auto version = currentVersion();
        const auto art = imagesEnabled() ? VersionArt::get().picture(version) : nullptr;
        const auto note = !imagesEnabled() || VersionArt::get().missing(version) ? "no picture" : "…";
        Elements loaders;
        const auto available = availableLoaders(version);
        for (std::size_t i = 0; i < available.size(); ++i) {
            loaders.push_back(text(" " + (available[i].empty() ? std::string("None") : loaderName(available[i])) + " ") |
                              highlight(static_cast<int>(i) == m_loader, m_focus == 1));
        }
        body = hbox({ vbox({ text(" Minecraft" + std::string(m_snapshots ? " (with snapshots)" : "")) | bold, vbox(std::move(versions)) | flex | reflect(m_versionBox) }) |
                          size(WIDTH, EQUAL, 28),
                      separator(), vbox({ pictureView(art, 32, 9, note), text(" " + version) | bold | center }), separator(),
                      vbox({ text(" Loader") | bold, vbox(std::move(loaders)) }) | size(WIDTH, GREATER_THAN, 14), filler() }) |
               flex;
    }
    Elements bottom;
    if (m_withName) {
        bottom.push_back(hbox({ text(" Name: "), m_nameInput->Render() | (m_focus == 2 ? inverted : underlined) | flex }));
    }
    bottom.push_back(hbox({ text(" "), text(m_withName ? "[ Create ]" : "[ Apply ]") | (m_focus == 3 ? inverted : bold) }));
    return vbox({ header(m_title), separator(), body, separator(), vbox(std::move(bottom)), separator(),
                  footer({ { "Tab", "next field" }, { "↑↓", "choose" }, { "s", "snapshots" }, { "Enter", m_withName ? "create" : "apply" },
                           { "Esc", "cancel" } }) });
}

bool VersionPicker::OnEvent(Event event)
{
    if (event == Event::Escape) {
        App::get().pop();
        return true;
    }
    if (event == Event::Tab || event == Event::TabReverse) {
        const int step = event == Event::Tab ? 1 : -1;
        do {
            m_focus = (m_focus + step + 4) % 4;
        } while (!m_withName && m_focus == 2);
        return true;
    }
    if (event == Event::Return) {
        submit();
        return true;
    }
    if (m_focus == 2) {
        return m_nameInput->OnEvent(event);
    }
    if (isKey(event, "s")) {
        const auto version = currentVersion();
        m_snapshots = !m_snapshots;
        const auto shown = shownVersions();
        const auto pos = std::ranges::find_if(shown, [&](const auto* entry) { return entry->version == version; });
        m_version = pos == shown.end() ? 0 : static_cast<int>(pos - shown.begin());
        updateName();
        return true;
    }
    if (m_focus == 0) {
        const int height = std::max(1, m_versionBox.y_max - m_versionBox.y_min + 1);
        if (moveCursor(event, m_version, static_cast<int>(shownVersions().size()), height)) {
            m_loader = std::min(m_loader, static_cast<int>(availableLoaders(currentVersion()).size()) - 1);
            updateName();
            return true;
        }
    }
    if (m_focus == 1 && moveCursor(event, m_loader, static_cast<int>(availableLoaders(currentVersion()).size()), 10)) {
        updateName();
        return true;
    }
    return false;
}

}  // namespace tui
