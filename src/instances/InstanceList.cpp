// SPDX-License-Identifier: GPL-3.0-only
#include "instances/InstanceList.h"

#include <algorithm>
#include <cctype>
#include <system_error>

#include "core/Fs.h"
#include "core/Ini.h"
#include "core/Paths.h"
#include "instances/GroupFile.h"
#include "instances/ReloadWarnings.h"
#include "instances/Uuid.h"
#include "meta/Meta.h"

namespace instances {

namespace {

// Groups and warnings sit beside the class (whose layout is fixed) under their own lock, always taken after
// InstanceList::m_mutex when both are needed.
std::mutex s_stateMutex;
GroupFile s_groups;
bool s_groupsLoaded = false;
std::vector<std::string> s_warnings;

std::string trimmed(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string lowered(std::string text)
{
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

/// Deletes a half-made instance directory unless release() was called.
class DirGuard {
   public:
    explicit DirGuard(std::filesystem::path dir) : m_dir(std::move(dir)) {}
    DirGuard(const DirGuard&) = delete;
    DirGuard& operator=(const DirGuard&) = delete;
    ~DirGuard()
    {
        if (!m_dir.empty()) {
            (void)core::fs::removeAll(m_dir);
        }
    }
    void release() { m_dir.clear(); }

   private:
    std::filesystem::path m_dir;
};

/// instance.cfg as Prism writes it for a new instance.
core::Status writeNewConfig(const std::filesystem::path& dir, const std::string& name)
{
    core::Ini ini;
    ini.set("ConfigVersion", "1.3");
    ini.set("InstanceType", "OneSix");
    ini.set("name", name);
    ini.set("uuid", randomUuid());
    return ini.save(dir / "instance.cfg");
}

/// Loads instgroups.json if reload() hasn't yet. Call with s_stateMutex held.
core::Status loadGroups()
{
    s_groupsLoaded = true;
    return s_groups.load(core::paths::data() / "instgroups.json", core::paths::instances() / "instgroups.json");
}

GroupFile& groups()
{
    if (!s_groupsLoaded) {
        (void)loadGroups();
    }
    return s_groups;
}

core::Status saveGroups()
{
    if (auto status = s_groups.save(); !status) {
        return core::fail("Couldn't save the instance groups: " + status.error());
    }
    return {};
}

}  // namespace

std::vector<std::string> reloadWarnings()
{
    std::lock_guard lock(s_stateMutex);
    return s_warnings;
}

InstanceList& InstanceList::get()
{
    static InstanceList s_list;
    return s_list;
}

core::Status InstanceList::reload()
{
    const auto root = core::paths::instances();
    if (auto status = core::fs::ensureDir(root); !status) {
        return status;
    }
    std::vector<std::shared_ptr<Instance>> loaded;
    std::vector<std::string> warnings;
    std::error_code error;
    for (std::filesystem::directory_iterator it(root, error), end; !error && it != end; it.increment(error)) {
        std::error_code entryError;
        if (!it->is_directory(entryError) || !std::filesystem::exists(it->path() / "instance.cfg", entryError)) {
            continue;
        }
        if (auto instance = Instance::load(it->path())) {
            loaded.push_back(std::move(*instance));
        } else {
            warnings.push_back("Skipped the instance \"" + it->path().filename().string() + "\": " + instance.error());
        }
    }
    if (error) {
        return core::fail("Couldn't read the instance folder " + root.string() + ": " + error.message() + ".");
    }

    std::lock_guard lock(m_mutex);
    m_instances = std::move(loaded);
    std::lock_guard stateLock(s_stateMutex);
    if (auto status = loadGroups(); !status) {
        warnings.push_back("Ignored the instance groups: " + status.error());
    }
    s_warnings = std::move(warnings);
    return {};
}

std::vector<std::shared_ptr<Instance>> InstanceList::all() const
{
    std::vector<std::pair<std::string, std::shared_ptr<Instance>>> keyed;
    {
        std::lock_guard lock(m_mutex);
        for (const auto& instance : m_instances) {
            keyed.emplace_back(lowered(instance->name()), instance);
        }
    }
    std::ranges::sort(keyed, [](const auto& a, const auto& b) {
        return a.first != b.first ? a.first < b.first : a.second->id() < b.second->id();
    });
    std::vector<std::shared_ptr<Instance>> out;
    out.reserve(keyed.size());
    for (auto& [key, instance] : keyed) {
        out.push_back(std::move(instance));
    }
    return out;
}

std::shared_ptr<Instance> InstanceList::find(const std::string& id) const
{
    std::lock_guard lock(m_mutex);
    const auto it = std::ranges::find_if(m_instances, [&](const auto& instance) { return instance->id() == id; });
    return it == m_instances.end() ? nullptr : *it;
}

core::Result<std::shared_ptr<Instance>> InstanceList::create(const NewInstance& spec, core::Job& job)
{
    if (spec.minecraftVersion.empty()) {
        return core::fail("Pick a Minecraft version for the new instance.");
    }
    auto instance = createEmpty(spec.name);
    if (!instance) {
        return instance;
    }
    const auto dir = (*instance)->dir();
    const auto id = (*instance)->id();
    auto undo = [&](std::string error) -> core::Result<std::shared_ptr<Instance>> {
        (void)remove(id);
        return core::fail(std::move(error));
    };

    auto profile = meta::PackProfile::load(dir);
    if (!profile) {
        return undo(profile.error());
    }
    profile->setComponent("net.minecraft", spec.minecraftVersion);
    if (!spec.loaderUid.empty()) {
        auto loaderVersion = spec.loaderVersion;
        if (loaderVersion.empty()) {
            auto picked = meta::pickLoaderVersion(spec.loaderUid, spec.minecraftVersion, job);
            if (!picked) {
                return undo(picked.error());
            }
            loaderVersion = std::move(*picked);
        }
        profile->setComponent(spec.loaderUid, loaderVersion);
    }
    if (job.cancelled()) {
        return undo("Cancelled.");
    }
    if (auto status = profile->resolve(job); !status) {
        return undo(status.error());
    }
    if (!spec.group.empty()) {
        if (auto status = setGroup(id, spec.group); !status) {
            job.warn(status.error());
        }
    }
    return instance;
}

core::Result<std::shared_ptr<Instance>> InstanceList::createEmpty(const std::string& name)
{
    const auto cleanName = trimmed(name);
    if (cleanName.empty()) {
        return core::fail("An instance needs a name.");
    }
    std::lock_guard lock(m_mutex);
    const auto dir = core::fs::uniqueName(core::paths::instances(), cleanName);
    SKINNY_TRY(core::fs::ensureDir(dir));
    DirGuard guard(dir);
    SKINNY_TRY(writeNewConfig(dir, cleanName));
    auto instance = Instance::load(dir);
    if (!instance) {
        return instance;
    }
    m_instances.push_back(*instance);
    guard.release();
    return instance;
}

core::Result<std::shared_ptr<Instance>> InstanceList::copy(const std::string& id, const std::string& newName)
{
    const auto source = find(id);
    if (!source) {
        return core::fail("There is no instance \"" + id + "\".");
    }
    const auto cleanName = trimmed(newName);
    if (cleanName.empty()) {
        return core::fail("An instance needs a name.");
    }

    // Claim the directory under the lock, copy without it (it can take a while).
    std::filesystem::path dir;
    {
        std::lock_guard lock(m_mutex);
        dir = core::fs::uniqueName(core::paths::instances(), cleanName);
        SKINNY_TRY(core::fs::ensureDir(dir));
    }
    DirGuard guard(dir);
    SKINNY_TRY(core::fs::copyTree(source->dir(), dir));

    auto ini = core::Ini::load(dir / "instance.cfg");
    if (!ini) {
        return core::fail(ini.error());
    }
    ini->set("name", cleanName);
    ini->set("uuid", randomUuid());
    for (const auto* key : { "lastLaunchTime", "totalTimePlayed", "lastTimePlayed" }) {
        ini->remove(key);
    }
    SKINNY_TRY(ini->save(dir / "instance.cfg"));

    auto instance = Instance::load(dir);
    if (!instance) {
        return instance;
    }
    std::lock_guard lock(m_mutex);
    m_instances.push_back(*instance);
    guard.release();
    std::lock_guard stateLock(s_stateMutex);
    if (const auto group = groups().group(id); !group.empty()) {
        groups().setGroup((*instance)->id(), group);
        (void)saveGroups();
    }
    return instance;
}

core::Status InstanceList::remove(const std::string& id)
{
    std::lock_guard lock(m_mutex);
    const auto it = std::ranges::find_if(m_instances, [&](const auto& instance) { return instance->id() == id; });
    if (it == m_instances.end()) {
        return core::fail("There is no instance \"" + id + "\".");
    }
    SKINNY_TRY(core::fs::removeAll((*it)->dir()));
    m_instances.erase(it);
    std::lock_guard stateLock(s_stateMutex);
    if (!groups().group(id).empty()) {
        groups().setGroup(id, {});
        return saveGroups();
    }
    return {};
}

std::string InstanceList::group(const std::string& id) const
{
    std::lock_guard lock(s_stateMutex);
    return groups().group(id);
}

core::Status InstanceList::setGroup(const std::string& id, const std::string& group)
{
    if (!find(id)) {
        return core::fail("There is no instance \"" + id + "\".");
    }
    std::lock_guard lock(s_stateMutex);
    groups().setGroup(id, trimmed(group));
    return saveGroups();
}

}  // namespace instances
