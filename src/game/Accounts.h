// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/Result.h"

namespace game::accounts {

/// An offline account. Stored in <data>/accounts.json in Prism's format (formatVersion 3, type "Offline").
struct Account {
    std::string name;
    std::string uuid;  ///< 32 lowercase hex digits, no dashes
    bool active = false;
};

core::Result<std::vector<Account>> load();
/// The UUID Minecraft uses for offline players: version-3 UUID of "OfflinePlayer:<name>".
std::string offlineUuid(const std::string& name);
/// Adds an account (or returns the existing one with that name); the first one becomes active. Names: 1-16
/// characters of A-Z a-z 0-9 _ (Minecraft's rule), else an error.
core::Result<Account> add(const std::string& name);
core::Status remove(const std::string& uuid);
core::Status setActive(const std::string& uuid);
/// The active account, else the first one, else none.
std::optional<Account> active();

}  // namespace game::accounts
