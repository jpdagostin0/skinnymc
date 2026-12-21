// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <memory>
#include <string>

#include <ftxui/component/component.hpp>

#include "content/Resources.h"
#include "instances/Instance.h"

namespace tui {

/// The screens besides the main one. \a changed callbacks run on the UI thread after something was created
/// or modified, so the caller can reload.
ftxui::Component accountsView(std::function<void()> changed);
/// New instance form (version list with key art, loaders, name, Create).
ftxui::Component createView(std::function<void()> created);
/// Edit an instance: Mods / Resource packs / Shader packs / Settings / Version pages.
ftxui::Component editView(std::shared_ptr<instances::Instance> instance, std::function<void()> changed);
/// Settings of \a instance (memory, Java, JVM arguments, window size), or the global ones when null.
ftxui::Component settingsView(std::shared_ptr<instances::Instance> instance);
/// The same as a page inside the edit view (no title or separators of its own).
ftxui::Component settingsPage(std::shared_ptr<instances::Instance> instance);
/// Search Modrinth/CurseForge and install into \a instance (\a kind: mods, packs), or modpacks as new instances
/// when \a instance is null and \a kind is Modpack.
ftxui::Component installView(std::shared_ptr<instances::Instance> instance, content::Kind kind, std::function<void()> changed);

}  // namespace tui
