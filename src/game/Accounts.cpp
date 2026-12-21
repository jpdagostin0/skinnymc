// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the game workstream
#include "game/Accounts.h"

namespace game::accounts {

core::Result<std::vector<Account>> load() { return std::vector<Account>{}; }
std::string offlineUuid(const std::string&) { return {}; }
core::Result<Account> add(const std::string&) { return core::fail("Not implemented yet."); }
core::Status remove(const std::string&) { return core::fail("Not implemented yet."); }
core::Status setActive(const std::string&) { return core::fail("Not implemented yet."); }
std::optional<Account> active() { return std::nullopt; }

}  // namespace game::accounts
