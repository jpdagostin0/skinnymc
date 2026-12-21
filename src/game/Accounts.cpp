// SPDX-License-Identifier: GPL-3.0-only
#include "game/Accounts.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <system_error>

#include "core/Hash.h"
#include "core/Json.h"
#include "core/Paths.h"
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
            return core::fail("The account list " + file.string() + " has an unknown format and couldn't be moved aside: " +
                              error.message() + ".");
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

/// The offline account an accounts.json entry describes, if it is one Prism would load.
std::optional<Account> offlineAccount(const core::Json& entry)
{
    if (core::value<std::string>(entry, "type") != "Offline") {
        return std::nullopt;
    }
    const auto profile = entry.find("profile");
    if (profile == entry.end()) {
        return std::nullopt;
    }
    const auto id = core::value<std::string>(*profile, "id");
    const auto name = core::value<std::string>(*profile, "name");
    if (id.empty()) {
        return std::nullopt;
    }
    return Account{ name, id, core::value<bool>(entry, "active", false) };
}

/// The offline accounts of the file, without duplicate profiles; only the last "active" one counts, as in
/// Prism's AccountList::loadV3.
std::vector<Account> offlineAccounts(const core::Json& root)
{
    std::vector<Account> out;
    for (const auto& entry : root.at("accounts")) {
        auto account = offlineAccount(entry);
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

/// Prism's MinecraftAccount::createOffline, saved with an entitlement like Prism writes after loading it.
core::Json newOfflineEntry(const std::string& name)
{
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch());
    return {
        { "entitlement", { { "canPlayMinecraft", true }, { "ownsMinecraft", true } } },
        { "profile",
          { { "capes", core::Json::array() },
            { "id", offlineUuid(name) },
            { "name", name },
            { "skin", { { "id", "" }, { "url", "" }, { "variant", "" } } } } },
        { "type", "Offline" },
        { "ygg",
          { { "extra", { { "clientToken", instances::randomUuid() }, { "userName", name } } },
            { "iat", now.count() },
            { "token", "0" } } },
    };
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
        const auto account = offlineAccount(entry);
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
    return offlineAccounts(*root);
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
    const auto existing = offlineAccounts(*root);
    if (const auto it = std::ranges::find_if(existing, [&](const Account& a) { return a.name == name; });
        it != existing.end()) {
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
        const auto account = offlineAccount(*it);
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
    const auto accounts = offlineAccounts(*root);
    if (std::ranges::none_of(accounts, [&](const Account& a) { return a.uuid == uuid; })) {
        return core::fail("There is no account with the UUID " + uuid + ".");
    }
    markActive(*root, uuid);
    return writeFile(*root);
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
