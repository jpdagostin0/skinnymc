// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the instances workstream
#include "instances/InstanceList.h"

namespace instances {

InstanceList& InstanceList::get()
{
    static InstanceList s_list;
    return s_list;
}
core::Status InstanceList::reload() { return {}; }
std::vector<std::shared_ptr<Instance>> InstanceList::all() const { return {}; }
std::shared_ptr<Instance> InstanceList::find(const std::string&) const { return nullptr; }
core::Result<std::shared_ptr<Instance>> InstanceList::create(const NewInstance&, core::Job&) { return core::fail("Not implemented yet."); }
core::Result<std::shared_ptr<Instance>> InstanceList::createEmpty(const std::string&) { return core::fail("Not implemented yet."); }
core::Result<std::shared_ptr<Instance>> InstanceList::copy(const std::string&, const std::string&) { return core::fail("Not implemented yet."); }
core::Status InstanceList::remove(const std::string&) { return core::fail("Not implemented yet."); }
std::string InstanceList::group(const std::string&) const { return {}; }
core::Status InstanceList::setGroup(const std::string&, const std::string&) { return core::fail("Not implemented yet."); }

}  // namespace instances
