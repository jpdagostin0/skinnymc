// SPDX-License-Identifier: GPL-3.0-only
// PackProfile::resolve: a port of Prism's ComponentUpdateTask (launcher/minecraft/ComponentUpdateTask.cpp).
#include <algorithm>
#include <map>

#include "core/Version.h"
#include "meta/ComponentFile.h"
#include "meta/MetaJson.h"
#include "meta/PackProfile.h"

namespace meta {

namespace {

/// Prism's RequireEx: a requirement merged over all components, with the first component that has it.
struct RequireEx {
    Require require;
    std::size_t indexOfFirstDependee = 0;
    std::vector<std::string> dependees;  ///< uids, for messages
};

using RequireMap = std::map<std::string, RequireEx>;  // sorted by uid like Prism's std::set<Require>

std::string nameOf(const Component& component)
{
    return component.cachedName.empty() ? displayName(component.uid) : component.cachedName;
}

std::string joinNames(const std::vector<std::string>& uids)
{
    std::string out;
    for (std::size_t i = 0; i < uids.size(); ++i) {
        out += (i == 0 ? "" : (i + 1 == uids.size() ? " and " : ", ")) + displayName(uids[i]);
    }
    return out;
}

/// Prism's composeRequirement: equal "equals" or one empty, the higher "suggests".
core::Status compose(RequireEx& into, const RequireEx& other)
{
    into.indexOfFirstDependee = std::min(into.indexOfFirstDependee, other.indexOfFirstDependee);
    into.dependees.insert(into.dependees.end(), other.dependees.begin(), other.dependees.end());
    auto& a = into.require;
    const auto& b = other.require;
    if (a.equals.empty()) {
        a.equals = b.equals;
    } else if (!b.equals.empty() && a.equals != b.equals) {
        return core::fail(joinNames(into.dependees) + " need different versions of " + displayName(a.uid) + " (" + a.equals + " and " +
                          b.equals + ").");
    }
    if (a.suggests.empty() || (!b.suggests.empty() && core::Version(a.suggests) < core::Version(b.suggests))) {
        a.suggests = b.suggests;
    }
    return {};
}

}  // namespace

core::Status PackProfile::resolve(core::Job& job)
{
    job.step("resolve", "Resolving the components");
    std::map<std::string, LoadedComponent> loaded;
    std::map<std::string, std::string> loadedVersion;

    auto find = [this](const std::string& uid) {
        const auto it = std::ranges::find(m_components, uid, &Component::uid);
        return it == m_components.end() ? nullptr : &*it;
    };
    auto isCustom = [&](const std::string& uid) {
        const auto it = loaded.find(uid);
        return it != loaded.end() && it->second.custom;
    };

    auto loadAll = [&]() -> core::Status {
        for (auto& component : m_components) {
            if (loaded.contains(component.uid) && loadedVersion[component.uid] == component.version) {
                continue;
            }
            auto file = loadComponentFile(m_dir, component.uid, component.version, job);
            if (!file) {
                return core::fail("Couldn't load " + nameOf(component) + " " + component.version + ": " + file.error());
            }
            const auto& version = file->file;
            if (!version.name.empty()) {
                component.cachedName = version.name;
            }
            component.cachedVersion = version.version;
            component.cachedRequires = version.requirements;
            if (version.conflicts.empty()) {
                component.extra.erase("cachedConflicts");
            } else {
                component.extra["cachedConflicts"] = serializeRequires(version.conflicts);
            }
            if (version.isVolatile) {
                component.extra["cachedVolatile"] = true;
            } else {
                component.extra.erase("cachedVolatile");
            }
            loadedVersion[component.uid] = component.version;
            loaded[component.uid] = std::move(*file);
        }
        return {};
    };

    // An important component (Minecraft) whose version changed since the last resolution drags the components
    // linked to it along (Prism's UpdateActionImportantChanged).
    std::vector<std::pair<std::string, std::string>> importantChanged;
    for (const auto& component : m_components) {
        if (component.important && !component.cachedVersion.empty() && component.cachedVersion != component.version) {
            importantChanged.emplace_back(component.uid, component.cachedVersion);
        }
    }
    SKINNY_TRY(loadAll());

    for (const auto& [uid, oldVersion] : importantChanged) {
        const auto* changed = find(uid);
        if (!changed || isCustom(uid)) {
            continue;
        }
        const auto newRequires = changed->cachedRequires;
        const auto newVersion = changed->version;
        const auto parentName = nameOf(*changed);
        auto oldJson = versionFile(uid, oldVersion, job);
        if (auto old = oldJson ? parseVersionFile(*oldJson, uid) : core::Result<VersionFile>(core::fail(oldJson.error()))) {
            for (const auto& oldRequire : old->requirements) {
                if (!std::ranges::contains(newRequires, oldRequire.uid, &Require::uid)) {
                    removeComponent(oldRequire.uid);
                }
            }
        }
        std::vector<std::string> linked;
        for (const auto& component : m_components) {
            if (std::ranges::contains(component.cachedRequires, uid, &Require::uid)) {
                linked.push_back(component.uid);
            }
        }
        for (const auto& require : newRequires) {
            if (find(require.uid)) {
                linked.push_back(require.uid);
            }
        }
        for (const auto& linkedUid : linked) {
            auto* component = find(linkedUid);
            if (!component || linkedUid == uid || isCustom(linkedUid)) {
                continue;
            }
            const auto parentRequire = std::ranges::find(newRequires, linkedUid, &Require::uid);
            if (parentRequire != newRequires.end() && !(parentRequire->equals.empty() && parentRequire->suggests.empty())) {
                component->version = parentRequire->equals.empty() ? parentRequire->suggests : parentRequire->equals;
                continue;
            }
            // the recommended version made for the new parent version, else the newest one made for it
            auto list = versions(linkedUid, job);
            if (!list) {
                return core::fail(list.error());
            }
            const VersionEntry* recommended = nullptr;
            const VersionEntry* latest = nullptr;
            for (const auto& entry : *list) {
                const bool fits = std::ranges::any_of(entry.requirements, [&](const Require& r) { return r.uid == uid && r.equals == newVersion; });
                if (!fits) {
                    continue;
                }
                if (entry.recommended && !recommended) {
                    recommended = &entry;
                }
                if (!latest || entry.releaseTime > latest->releaseTime) {
                    latest = &entry;
                }
            }
            const auto* pick = recommended ? recommended : latest;
            if (!pick) {
                return core::fail("No compatible version of " + nameOf(*component) + " found for " + parentName + " " + newVersion + ".");
            }
            component->version = pick->version;
        }
    }

    // Prism loops through loading and resolving until nothing changes; a bound guards against cycles.
    for (int round = 0; round < 32; ++round) {
        SKINNY_TRY(loadAll());

        RequireMap all;
        for (;;) {
            all.clear();
            for (std::size_t index = 0; index < m_components.size(); ++index) {
                for (const auto& require : m_components[index].cachedRequires) {
                    RequireEx entry{ require, index, { m_components[index].uid } };
                    if (auto it = all.find(require.uid); it != all.end()) {
                        SKINNY_TRY(compose(it->second, entry));
                    } else {
                        all.emplace(require.uid, std::move(entry));
                    }
                }
            }
            // volatile dependency-only components nothing needs anymore go away
            const auto removed = std::erase_if(m_components, [&](const Component& component) {
                return component.dependencyOnly && core::value<bool>(component.extra, "cachedVolatile") && !all.contains(component.uid);
            });
            if (removed == 0) {
                break;
            }
        }

        std::vector<RequireEx> toAdd;
        std::vector<RequireEx> toChange;
        for (const auto& [uid, entry] : all) {
            const auto* component = find(uid);
            if (!component) {
                toAdd.push_back(entry);
                continue;
            }
            if (entry.require.equals.empty() || component->version == entry.require.equals) {
                continue;
            }
            if (component->dependencyOnly && !isCustom(uid)) {
                toChange.push_back(entry);
                continue;
            }
            return core::fail(joinNames(entry.dependees) + " need" + (entry.dependees.size() == 1 ? "s " : " ") + nameOf(*component) + " " +
                              entry.require.equals + ", but the instance has " + component->version + ".");
        }

        if (toAdd.empty() && toChange.empty()) {
            break;
        }
        for (const auto& add : toAdd) {
            Component component;
            component.uid = add.require.uid;
            component.cachedName = displayName(component.uid);
            component.dependencyOnly = true;
            if (!add.require.equals.empty()) {
                component.version = add.require.equals;
            } else if (!add.require.suggests.empty()) {
                component.version = add.require.suggests;
            } else if (component.uid == "org.lwjgl") {
                component.version = "2.9.1";
            } else if (component.uid == "org.lwjgl3") {
                component.version = "3.1.2";
            } else if (component.uid == "net.fabricmc.intermediary" || component.uid == "org.quiltmc.hashed") {
                component.version = minecraftVersion();
            }
            const auto at = std::min(add.indexOfFirstDependee, m_components.size());
            m_components.insert(m_components.begin() + static_cast<std::ptrdiff_t>(at), std::move(component));
        }
        for (const auto& change : toChange) {
            find(change.require.uid)->version = change.require.equals;
        }
    }

    // Prism's finalizeComponents, with its errors (and the meta files' conflicts) as failures
    for (const auto& component : m_components) {
        for (const auto& require : component.cachedRequires) {
            const auto* found = find(require.uid);
            if (!found) {
                return core::fail(nameOf(component) + " is missing its requirement " + displayName(require.uid) + ".");
            }
            if (!require.equals.empty() && require.equals != found->version) {
                return core::fail(nameOf(component) + " needs " + nameOf(*found) + " " + require.equals + ", but the instance has " +
                                  found->version + ".");
            }
            if (!require.suggests.empty() && require.suggests != found->version) {
                job.warn(nameOf(*found) + ", a dependency of " + nameOf(component) + ", is not the suggested version " + require.suggests + ".");
            }
        }
        for (const auto& conflict : parseRequires(component.extra, "cachedConflicts")) {
            const auto* found = find(conflict.uid);
            if (found && !isCustom(conflict.uid) && !found->disabled && !component.disabled) {
                return core::fail(nameOf(component) + " and " + nameOf(*found) + " don't work together. Remove one of them.");
            }
        }
    }
    return save();
}

}  // namespace meta
