// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <vector>

namespace instances {

/// What the last InstanceList::reload() skipped, as full sentences for the user (instances that couldn't be
/// loaded, an unreadable instgroups.json). reload() itself still succeeds in those cases, like Prism.
std::vector<std::string> reloadWarnings();

}  // namespace instances
