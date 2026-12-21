// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Result.h"
#include "instances/Instance.h"

namespace instances {

struct NewInstance {
    std::string name;
    std::string minecraftVersion;
    std::string loaderUid;      ///< empty: vanilla
    std::string loaderVersion;  ///< empty with a loader: meta::pickLoaderVersion
    std::string group;
};

/// The instances in paths::instances() plus their groups (instgroups.json, Prism's format). Thread-safe.
class InstanceList {
   public:
    static InstanceList& get();

    core::Status reload();
    /// Sorted by name (case-insensitive).
    std::vector<std::shared_ptr<Instance>> all() const;
    std::shared_ptr<Instance> find(const std::string& id) const;

    /// A new instance: directory named after the name (made unique), instance.cfg (InstanceType=OneSix,
    /// ConfigVersion=1.3, name, a fresh uuid), mmc-pack.json with Minecraft and the loader, resolved. Doesn't
    /// download game files (that happens at launch).
    core::Result<std::shared_ptr<Instance>> create(const NewInstance& spec, core::Job& job);
    /// An empty instance with \a name (for imports, which fill it themselves); not yet resolved.
    core::Result<std::shared_ptr<Instance>> createEmpty(const std::string& name);
    core::Result<std::shared_ptr<Instance>> copy(const std::string& id, const std::string& newName);
    core::Status remove(const std::string& id);

    std::string group(const std::string& id) const;
    core::Status setGroup(const std::string& id, const std::string& group);

   private:
    InstanceList() = default;
    mutable std::mutex m_mutex;
    std::vector<std::shared_ptr<Instance>> m_instances;
};

}  // namespace instances
