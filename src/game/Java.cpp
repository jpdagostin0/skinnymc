// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the game workstream
#include "game/Java.h"

namespace game::java {

std::vector<std::filesystem::path> candidates() { return {}; }
core::Result<Install> check(const std::filesystem::path&) { return core::fail("Not implemented yet."); }
std::vector<Install> findAll(core::Job&) { return {}; }
core::Result<Install> forInstance(instances::Instance&, const meta::LaunchProfile&, core::Job&) { return core::fail("Not implemented yet."); }
core::Result<Install> download(int, const std::string&, core::Job&) { return core::fail("Not implemented yet."); }

}  // namespace game::java
