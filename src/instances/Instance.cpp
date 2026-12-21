// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the instances workstream
#include "instances/Instance.h"

namespace instances {

Instance::Instance(std::filesystem::path dir) : m_dir(std::move(dir)), m_id(m_dir.filename().string()), m_config(m_dir / "instance.cfg") {}
core::Result<std::shared_ptr<Instance>> Instance::load(const std::filesystem::path& dir)
{
    auto instance = std::shared_ptr<Instance>(new Instance(dir));
    SKINNY_TRY(instance->m_config.load());
    return instance;
}
std::filesystem::path Instance::gameDir() const { return m_dir / "minecraft"; }
std::string Instance::name() const { return m_config.getString("name"); }
core::Status Instance::setName(const std::string&) { return core::fail("Not implemented yet."); }
std::string Instance::setting(const std::string& key) const { return m_config.getString(key); }
void Instance::setOverride(const std::string&, std::string) {}
void Instance::clearOverride(const std::string&) {}
std::int64_t Instance::lastLaunch() const { return 0; }
void Instance::recordLaunch(std::int64_t, std::int64_t) {}

}  // namespace instances
