// SPDX-License-Identifier: GPL-3.0-only
#include "game/Accounts.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <system_error>

#include "core/Hash.h"
#include "core/Json.h"
#include "core/Paths.h"
#include "game/Yggdrasil.h"
#include "instances/Uuid.h"

namespace game::accounts {

namespace {

// Prism's AccountListVersion::MojangMSA.
constexpr int s_formatVersion = 3;

std::mutex s_mutex;

core::Json emptyList()
{
    return { { "accounts", core::Json::array() }, { "formatVersion", s_formatVersion } };
}

/// accounts.json as stored. Like Prism, a file of another format version is moved to accounts-old.json and the
/// list starts empty. Call with s_mutex held.
core::Result<core::Json> readFile()
{
    const auto file = core::paths::accounts();
    std::error_code error;
    if (!std::filesystem::exists(file, error)) {
        return emptyList();
    }
    auto root = core::readJson(file);
    if (!root) {
        return core::fail(root.error());
    }
    if (!root->is_object() || core::value<int>(*root, "formatVersion", 0) != s_formatVersion) {
        std::filesystem::rename(file, file.parent_path() / "accounts-old.json", error);
        if (error) {
            return core::fail("The account list " + file.string() +
                              " has an unknown format and couldn't be moved aside: " + error.message() + ".");
        }
        return emptyList();
    }
    if (!(*root)["accounts"].is_array()) {
        (*root)["accounts"] = core::Json::array();
    }
    return root;
}

core::Status writeFile(const core::Json& root)
{
    if (auto status = core::writeJson(core::paths::accounts(), root); !status) {
        return core::fail("Couldn't save the accounts: " + status.error());
    }
    return {};
}

/// The account an accounts.json entry describes, if it is one this launcher plays with.
std::optional<Account> parseAccount(const core::Json& entry)
{
    Account account;
    const auto type = core::value<std::string>(entry, "type");
    if (type == "AuthlibInjector") {
        account.type = AccountType::Yggdrasil;
        account.server = core::value<std::string>(entry, "authlibInjectorUrl");
    } else if (type == "Elyby") {
        // Fjord's old Ely.by entries; saved as AuthlibInjector ones the next time they change
        account.type = AccountType::Yggdrasil;
        account.server = s_elyBy;
    } else if (type != "Offline") {
        return std::nullopt;
    }
    const auto profile = entry.find("profile");
    if (profile == entry.end()) {
        return std::nullopt;
    }
    account.uuid = core::value<std::string>(*profile, "id");
    account.name = core::value<std::string>(*profile, "name");
    account.active = core::value<bool>(entry, "active", false);
    if (const auto ygg = entry.find("ygg"); ygg != entry.end()) {
        account.userName = core::value<std::string>(core::value<core::Json>(*ygg, "extra"), "userName");
    }
    if (account.uuid.empty() || (account.type == AccountType::Yggdrasil && account.server.empty())) {
        return std::nullopt;
    }
    return account;
}

/// The accounts of the file, without duplicate profiles; only the last "active" one counts, as in Prism's
/// AccountList::loadV3.
std::vector<Account> accountsOf(const core::Json& root)
{
    std::vector<Account> out;
    for (const auto& entry : root.at("accounts")) {
        auto account = parseAccount(entry);
        if (!account || std::ranges::any_of(out, [&](const Account& a) { return a.uuid == account->uuid; })) {
            continue;
        }
        if (account->active) {
            for (auto& other : out) {
                other.active = false;
            }
        }
        out.push_back(std::move(*account));
    }
    return out;
}

std::int64_t nowSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string newClientToken()
{
    auto token = instances::randomUuid();
    std::erase(token, '-');
    return token;
}

/// Prism's MinecraftAccount::createOffline, saved with an entitlement like Prism writes after loading it.
core::Json newOfflineEntry(const std::string& name)
{
    return {
        { "entitlement", { { "canPlayMinecraft", true }, { "ownsMinecraft", true } } },
        { "profile",
          { { "capes", core::Json::array() },
            { "id", offlineUuid(name) },
            { "name", name },
            { "skin", { { "id", "" }, { "url", "" }, { "variant", "" } } } } },
        { "type", "Offline" },
        { "ygg",
          { { "extra", { { "clientToken", newClientToken() }, { "userName", name } } }, { "iat", nowSeconds() }, { "token", "0" } } },
    };
}

/// Fjord's MinecraftAccount::createFromUsernameAuthlibInjector plus what its login steps store.
void writeYggdrasil(core::Json& entry, const std::string& root, const std::string& userName, const yggdrasil::Login& login,
                    const std::string& metadata)
{
    entry["type"] = "AuthlibInjector";
    entry["authlibInjectorUrl"] = root;
    entry["customAuthServerUrl"] = root + "/authserver";
    entry["customAccountServerUrl"] = root + "/api";
    entry["customSessionServerUrl"] = root + "/sessionserver";
    entry["customServicesServerUrl"] = root + "/minecraftservices";
    if (!metadata.empty() || !entry.contains("authlibInjectorMetadata")) {
        entry["authlibInjectorMetadata"] = metadata;
    }
    entry["entitlement"] = { { "canPlayMinecraft", true }, { "ownsMinecraft", true } };
    auto& profile = entry["profile"];
    if (!profile.is_object() || core::value<std::string>(profile, "id") != login.id) {
        profile = { { "capes", core::Json::array() }, { "skin", { { "id", "" }, { "url", "" }, { "variant", "" } } } };
    }
    profile["id"] = login.id;
    profile["name"] = login.name;
    entry["ygg"] = { { "extra", { { "clientToken", login.clientToken }, { "userName", userName } } }, { "iat", nowSeconds() }, { "token", login.accessToken } };
}

/// The entry of the Yggdrasil account with that UUID. Call with s_mutex held.
core::Json* yggdrasilEntry(core::Json& root, const std::string& uuid)
{
    for (auto& entry : root["accounts"]) {
        const auto account = parseAccount(entry);
        if (account && account->uuid == uuid && account->type == AccountType::Yggdrasil) {
            return &entry;
        }
    }
    return nullptr;
}

/// Saves a new login for an account (s_mutex taken here).
core::Status saveLogin(const Account& account, const std::string& root, const yggdrasil::Login& login, const std::string& metadata)
{
    std::lock_guard lock(s_mutex);
    auto file = readFile();
    if (!file) {
        return core::fail(file.error());
    }
    auto* entry = yggdrasilEntry(*file, account.uuid);
    if (!entry) {
        return core::fail("The account " + account.name + " was removed meanwhile.");
    }
    writeYggdrasil(*entry, root, account.userName, login, metadata);
    return writeFile(*file);
}

bool validName(const std::string& name)
{
    return !name.empty() && name.size() <= 16 && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    });
}

void markActive(core::Json& root, const std::string& uuid)
{
    for (auto& entry : root["accounts"]) {
        const auto account = parseAccount(entry);
        if (account && account->uuid == uuid) {
            entry["active"] = true;
        } else if (entry.is_object()) {
            entry.erase("active");
        }
    }
}

}  // namespace

core::Result<std::vector<Account>> load()
{
    std::lock_guard lock(s_mutex);
    auto root = readFile();
    if (!root) {
        return core::fail(root.error());
    }
    return accountsOf(*root);
}

std::string offlineUuid(const std::string& name)
{
    // Java's UUID.nameUUIDFromBytes, as Minecraft computes offline players' UUIDs.
    auto digest = core::hash::md5Raw("OfflinePlayer:" + name);
    digest[6] = static_cast<char>((static_cast<unsigned char>(digest[6]) & 0x0f) | 0x30);
    digest[8] = static_cast<char>((static_cast<unsigned char>(digest[8]) & 0x3f) | 0x80);
    static constexpr char s_hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(32);
    for (const auto c : digest) {
        const auto byte = static_cast<unsigned char>(c);
        out += s_hex[byte >> 4];
        out += s_hex[byte & 0x0f];
    }
    return out;
}

core::Result<Account> add(const std::string& name)
{
    if (!validName(name)) {
        return core::fail("\"" + name + "\" isn't a valid player name: use 1 to 16 letters, digits or underscores.");
    }
    std::lock_guard lock(s_mutex);
    auto root = readFile();
    if (!root) {
        return core::fail(root.error());
    }
    const auto existing = accountsOf(*root);
    if (const auto it = std::ranges::find_if(existing, [&](const Account& a) { return a.type == AccountType::Offline && a.name == name; }); it != existing.end()) {
        return *it;
    }
    Account account{ name, offlineUuid(name), false };
    (*root)["accounts"].push_back(newOfflineEntry(name));
    if (std::ranges::none_of(existing, &Account::active)) {
        markActive(*root, account.uuid);
        account.active = true;
    }
    SKINNY_TRY(writeFile(*root));
    return account;
}

core::Status remove(const std::string& uuid)
{
    std::lock_guard lock(s_mutex);
    auto root = readFile();
    if (!root) {
        return core::fail(root.error());
    }
    auto& entries = (*root)["accounts"];
    const auto before = entries.size();
    for (auto it = entries.begin(); it != entries.end();) {
        const auto account = parseAccount(*it);
        it = account && account->uuid == uuid ? entries.erase(it) : it + 1;
    }
    if (entries.size() == before) {
        return core::fail("There is no account with the UUID " + uuid + ".");
    }
    return writeFile(*root);
}

core::Status setActive(const std::string& uuid)
{
    std::lock_guard lock(s_mutex);
    auto root = readFile();
    if (!root) {
        return core::fail(root.error());
    }
    const auto accounts = accountsOf(*root);
    if (std::ranges::none_of(accounts, [&](const Account& a) { return a.uuid == uuid; })) {
        return core::fail("There is no account with the UUID " + uuid + ".");
    }
    markActive(*root, uuid);
    return writeFile(*root);
}

core::Result<std::string> apiRoot(const std::string& server, core::Job* job)
{
    return yggdrasil::apiRoot(server, job);
}

std::string serverName(const Account& account)
{
    if (account.type == AccountType::Offline) {
        return "offline";
    }
    if (account.server == s_elyBy) {
        return "Ely.by";
    }
    auto host = account.server;
    if (const auto scheme = host.find("://"); scheme != std::string::npos) {
        host.erase(0, scheme + 3);
    }
    return host.substr(0, host.find('/'));
}

core::Result<Account> addYggdrasil(const std::string& server, const std::string& userName, const std::string& password, core::Job* job)
{
    if (userName.empty() || password.empty()) {
        return core::fail("Give the account's login and password.");
    }
    auto root = yggdrasil::apiRoot(server, job);
    if (!root) {
        return core::fail(root.error());
    }
    auto login = yggdrasil::authenticate(*root, userName, password, newClientToken(), job);
    if (!login) {
        return core::fail("Couldn't log in on " + *root + ": " + login.error());
    }
    // optional: the agent fetches it itself when it's missing
    const auto metadata = yggdrasil::metadata(*root, job).value_or("");

    std::lock_guard lock(s_mutex);
    auto file = readFile();
    if (!file) {
        return core::fail(file.error());
    }
    const auto existing = accountsOf(*file);
    auto* entry = yggdrasilEntry(*file, login->id);
    if (!entry) {
        (*file)["accounts"].push_back(core::Json::object());
        entry = &(*file)["accounts"].back();
    }
    writeYggdrasil(*entry, *root, userName, *login, metadata);
    Account account{ login->name, login->id, false, AccountType::Yggdrasil, *root, userName };
    if (std::ranges::none_of(existing, &Account::active)) {
        markActive(*file, account.uuid);
        account.active = true;
    } else {
        account.active = core::value<bool>(*entry, "active", false);
    }
    SKINNY_TRY(writeFile(*file));
    return account;
}

core::Status login(const std::string& uuid, const std::string& password, core::Job* job)
{
    auto all = load();
    if (!all) {
        return core::fail(all.error());
    }
    const auto it = std::ranges::find_if(*all, [&](const Account& a) { return a.uuid == uuid && a.type == AccountType::Yggdrasil; });
    if (it == all->end()) {
        return core::fail("There is no server account with the UUID " + uuid + ".");
    }
    std::string clientToken;
    {
        std::lock_guard lock(s_mutex);
        auto file = readFile();
        if (file) {
            if (auto* entry = yggdrasilEntry(*file, uuid)) {
                clientToken = core::value<std::string>(core::value<core::Json>(core::value<core::Json>(*entry, "ygg"), "extra"), "clientToken");
            }
        }
    }
    auto login = yggdrasil::authenticate(it->server, it->userName.empty() ? it->name : it->userName, password,
                                         clientToken.empty() ? newClientToken() : clientToken, job);
    if (!login) {
        return core::fail("Couldn't log in on " + serverName(*it) + ": " + login.error());
    }
    if (login->id != uuid) {
        return core::fail("That login belongs to another player (" + login->name + ").");
    }
    return saveLogin(*it, it->server, *login, yggdrasil::metadata(it->server, job).value_or(""));
}

core::Result<Session> session(const Account& account, core::Job& job)
{
    Session session{ account.name, account.uuid.empty() ? offlineUuid(account.name) : account.uuid };
    if (account.type == AccountType::Offline) {
        return session;
    }
    yggdrasil::Login saved;
    {
        std::lock_guard lock(s_mutex);
        auto file = readFile();
        if (!file) {
            return core::fail(file.error());
        }
        auto* entry = yggdrasilEntry(*file, account.uuid);
        if (!entry) {
            return core::fail("There is no server account with the UUID " + account.uuid + ".");
        }
        const auto ygg = core::value<core::Json>(*entry, "ygg");
        saved = { core::value<std::string>(ygg, "token"), core::value<std::string>(core::value<core::Json>(ygg, "extra"), "clientToken"),
                  account.uuid, account.name };
        session.metadata = core::value<std::string>(*entry, "authlibInjectorMetadata");
    }
    session.userType = "msa";
    session.server = account.server;
    session.accessToken = saved.accessToken;

    const auto expired = [&] {
        return core::fail("The " + serverName(account) + " login of " + account.name +
                          " has expired. Log in again: in the accounts list (F10, u) select it and press l.");
    };
    if (saved.accessToken.empty() || saved.accessToken == "0") {
        return expired();
    }
    job.step("launch", "Checking the " + serverName(account) + " login of " + account.name);
    auto valid = yggdrasil::validate(account.server, saved, &job);
    if (!valid) {
        job.warn("Couldn't reach " + serverName(account) + " (" + valid.error() + "); using the saved login.");
        return session;
    }
    if (*valid) {
        return session;
    }
    auto refreshed = yggdrasil::refresh(account.server, saved, &job);
    if (!refreshed) {
        job.warn("Couldn't refresh the login on " + serverName(account) + " (" + refreshed.error() + "); using the saved one.");
        return session;
    }
    if (!*refreshed) {
        return expired();
    }
    session.accessToken = (*refreshed)->accessToken;
    session.name = (*refreshed)->name;
    if (session.metadata.empty()) {
        session.metadata = yggdrasil::metadata(account.server, &job).value_or("");
    }
    if (auto saved = saveLogin(account, account.server, **refreshed, session.metadata); !saved) {
        job.warn(saved.error());
    }
    return session;
}

std::optional<Account> active()
{
    auto accounts = load();
    if (!accounts || accounts->empty()) {
        return std::nullopt;
    }
    const auto it = std::ranges::find_if(*accounts, &Account::active);
    return it != accounts->end() ? *it : accounts->front();
}

}  // namespace game::accounts
