// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Result.h"

namespace game::accounts {

enum class AccountType {
    Offline,
    Yggdrasil,  ///< an account on an authlib-injector (Yggdrasil) server: Ely.by, Drasl, ...
};

/// An account in <data>/accounts.json (formatVersion 3): Prism's "Offline" entries and Fjord Launcher's
/// "AuthlibInjector" ones (legacy "Elyby" entries are read as Ely.by accounts). Other entries are kept unchanged.
struct Account {
    std::string name;  ///< player name
    std::string uuid;  ///< 32 lowercase hex digits, no dashes
    bool active = false;
    AccountType type = AccountType::Offline;
    std::string server;    ///< Yggdrasil: the authlib-injector API root, e.g. https://authserver.ely.by/api/authlib-injector
    std::string userName;  ///< Yggdrasil: what was typed to log in (e-mail or player name)
};

/// What a game launch needs from an account.
struct Session {
    std::string name;
    std::string uuid;
    std::string accessToken = "0";
    std::string userType = "offline";  ///< "msa" for Yggdrasil accounts, as in Fjord (1.19.3+ profile keys need it)
    std::string server;                ///< authlib-injector API root; empty for offline accounts
    std::string metadata;              ///< the server's API metadata, base64, for the agent to prefetch
};

inline constexpr const char* s_elyBy = "https://authserver.ely.by/api/authlib-injector";

core::Result<std::vector<Account>> load();
/// The UUID Minecraft uses for offline players: version-3 UUID of "OfflinePlayer:<name>".
std::string offlineUuid(const std::string& name);
/// Adds an offline account (or returns the existing one with that name); the first account becomes active.
/// Names: 1-16 characters of A-Z a-z 0-9 _ (Minecraft's rule), else an error.
core::Result<Account> add(const std::string& name);
/// Logs in on a Yggdrasil server and adds the account (replacing an entry for the same player). \a server is
/// "ely.by" or a server URL (see apiRoot). The password isn't stored, only the access token. The first account
/// becomes active.
core::Result<Account> addYggdrasil(const std::string& server, const std::string& userName, const std::string& password,
                                   core::Job* job = nullptr);
/// Logs a Yggdrasil account in again (its token expired).
core::Status login(const std::string& uuid, const std::string& password, core::Job* job = nullptr);
core::Status remove(const std::string& uuid);
core::Status setActive(const std::string& uuid);
/// The active account, else the first one, else none.
std::optional<Account> active();
/// The session to play with: offline accounts as they are; Yggdrasil accounts get their token validated and,
/// if needed, refreshed (and saved). An expired login fails, asking to log in again; when the server can't be
/// reached the saved token is used with a warning.
core::Result<Session> session(const Account& account, core::Job& job);

/// The authlib-injector API root for what the user typed: "ely.by" is Ely.by; other text is a URL (https://
/// assumed) whose X-Authlib-Injector-API-Location header, if any, points to the root (authlib-injector's rule).
core::Result<std::string> apiRoot(const std::string& server, core::Job* job = nullptr);
/// A short name for an account's server: "Ely.by", else the host.
std::string serverName(const Account& account);

}  // namespace game::accounts
