// SPDX-License-Identifier: GPL-3.0-only
#include "game/Yggdrasil.h"

#include <algorithm>
#include <cctype>
#include <chrono>

#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/coding.h>

#include "core/Fs.h"
#include "core/Json.h"
#include "core/Paths.h"
#include "game/Accounts.h"
#include "net/Http.h"

namespace game::yggdrasil {

namespace {

constexpr const char* s_lokiMeta = "https://meta.unmojang.org/v1/org.unmojang.loki/";

std::string trimSlash(std::string url)
{
    while (url.size() > 1 && url.back() == '/') {
        url.pop_back();
    }
    return url;
}

struct Reply {
    long status = 0;
    core::Json body;
};

/// A JSON POST whose error replies are returned, not failed: the server explains them in the body.
core::Result<Reply> post(const std::string& url, const core::Json& body, core::Job* job)
{
    net::Request request{ url, { "Content-Type: application/json", "Accept: application/json" }, "POST", body.dump(), true };
    auto response = net::request(request, job);
    if (!response) {
        return core::fail(response.error());
    }
    Reply reply{ response->status, core::Json::object() };
    if (!response->body.empty()) {
        reply.body = core::Json::parse(response->body, nullptr, false);
    }
    return reply;
}

/// The server's own message for a failed request (Yggdrasil's {"error", "errorMessage"}), else the status.
std::string serverError(const Reply& reply, const std::string& url)
{
    if (auto message = core::value<std::string>(reply.body, "errorMessage"); !message.empty()) {
        return message;
    }
    return url + ": the server answered " + std::to_string(reply.status) + ".";
}

core::Json profileJson(const Login& login)
{
    return { { "id", login.id }, { "name", login.name } };
}

/// The token and player of a successful authenticate/refresh reply; \a select is set when the account has
/// several players and none was selected yet.
core::Result<Login> readLogin(const core::Json& body, const std::string& clientToken, const std::string& userName, bool& select)
{
    Login login{ core::value<std::string>(body, "accessToken"), core::value<std::string>(body, "clientToken"), {}, {} };
    if (login.accessToken.empty()) {
        return core::fail("The server didn't send an access token.");
    }
    if (login.clientToken.empty()) {
        return core::fail("The server didn't send a client token.");
    }
    if (!clientToken.empty() && login.clientToken != clientToken) {
        return core::fail("The server changed the client token, which isn't supported.");
    }
    select = false;
    auto profile = body.contains("selectedProfile") ? body["selectedProfile"] : core::Json();
    if (!profile.is_object()) {
        const auto available = body.contains("availableProfiles") ? body["availableProfiles"] : core::Json::array();
        if (!available.is_array() || available.empty()) {
            return core::fail("This account has no Minecraft player.");
        }
        if (available.size() == 1) {
            profile = available[0];
        } else {
            std::string names;
            for (const auto& candidate : available) {
                const auto name = core::value<std::string>(candidate, "name");
                const bool same = std::ranges::equal(name, userName, [](char a, char b) { return std::tolower(a) == std::tolower(b); });
                if (same) {
                    profile = candidate;
                }
                names += (names.empty() ? "" : ", ") + name;
            }
            if (!profile.is_object()) {
                return core::fail("This account has several players (" + names + "); log in with the name of the one to play.");
            }
        }
        select = true;
    }
    login.id = core::value<std::string>(profile, "id");
    login.name = core::value<std::string>(profile, "name");
    if (login.id.empty()) {
        return core::fail("The server didn't send the player's UUID.");
    }
    std::erase(login.id, '-');
    return login;
}

core::Json refreshBody(const Login& login, bool select)
{
    core::Json body{ { "accessToken", login.accessToken }, { "clientToken", login.clientToken }, { "requestUser", false } };
    if (select) {
        body["selectedProfile"] = profileJson(login);
    }
    return body;
}

}  // namespace

std::string resolveUrl(const std::string& base, const std::string& location)
{
    if (location.find("://") != std::string::npos) {
        return location;
    }
    const auto schemeEnd = base.find("://");
    if (schemeEnd == std::string::npos) {
        return location;
    }
    if (location.starts_with("//")) {
        return base.substr(0, schemeEnd + 1) + location;
    }
    const auto pathStart = base.find('/', schemeEnd + 3);
    const auto origin = base.substr(0, pathStart);
    if (location.starts_with("/")) {
        return origin + location;
    }
    if (pathStart == std::string::npos) {
        return origin + "/" + location;
    }
    return base.substr(0, base.rfind('/') + 1) + location;
}

core::Result<std::string> apiRoot(const std::string& server, core::Job* job)
{
    auto url = server;
    std::erase_if(url, [](char c) { return c == ' ' || c == '\t'; });
    if (url.empty()) {
        return core::fail("Give the server's address, or ely.by.");
    }
    if (url == "ely.by" || url == "elyby" || url == "https://ely.by" || url == "https://account.ely.by") {
        return std::string(accounts::s_elyBy);
    }
    if (url.find("://") == std::string::npos) {
        url = "https://" + url;
    }
    net::Request request{ url, { "Accept: application/json" }, "GET", "", true };
    auto response = net::request(request, job);
    if (!response) {
        return core::fail("Couldn't reach " + url + ": " + response.error());
    }
    if (const auto it = response->headers.find("x-authlib-injector-api-location"); it != response->headers.end() && !it->second.empty()) {
        return trimSlash(resolveUrl(response->effectiveUrl.empty() ? url : response->effectiveUrl, it->second));
    }
    return trimSlash(url);
}

core::Result<Login> authenticate(const std::string& root, const std::string& userName, const std::string& password,
                                 const std::string& clientToken, core::Job* job)
{
    const auto url = root + "/authserver/authenticate";
    const core::Json body{ { "agent", { { "name", "Minecraft" }, { "version", 1 } } },
                           { "username", userName },
                           { "password", password },
                           { "clientToken", clientToken },
                           { "requestUser", false } };
    auto reply = post(url, body, job);
    if (!reply) {
        return core::fail(reply.error());
    }
    if (reply->status != 200) {
        return core::fail(serverError(*reply, url));
    }
    bool select = false;
    auto login = readLogin(reply->body, clientToken, userName, select);
    if (!login || !select) {
        return login;
    }
    // the spec wants a refresh right after picking one of several players
    auto selected = post(root + "/authserver/refresh", refreshBody(*login, true), job);
    if (!selected) {
        return core::fail(selected.error());
    }
    if (selected->status != 200) {
        return core::fail(serverError(*selected, root + "/authserver/refresh"));
    }
    bool again = false;
    auto refreshed = readLogin(selected->body, clientToken, login->name, again);
    if (refreshed && again) {
        return core::fail("The server didn't keep the selected player.");
    }
    return refreshed;
}

core::Result<bool> validate(const std::string& root, const Login& login, core::Job* job)
{
    auto reply = post(root + "/authserver/validate", { { "accessToken", login.accessToken }, { "clientToken", login.clientToken } }, job);
    if (!reply) {
        return core::fail(reply.error());
    }
    return reply->status == 204 || reply->status == 200;
}

core::Result<std::optional<Login>> refresh(const std::string& root, const Login& login, core::Job* job)
{
    const auto url = root + "/authserver/refresh";
    auto reply = post(url, refreshBody(login, false), job);
    if (!reply) {
        return core::fail(reply.error());
    }
    if (reply->status == 401 || reply->status == 403) {
        return std::optional<Login>();
    }
    if (reply->status != 200) {
        return core::fail(serverError(*reply, url));
    }
    bool select = false;
    auto refreshed = readLogin(reply->body, login.clientToken, login.name, select);
    if (!refreshed) {
        return core::fail(refreshed.error());
    }
    if (refreshed->id.empty()) {
        refreshed->id = login.id;
        refreshed->name = login.name;
    }
    return std::optional<Login>(std::move(*refreshed));
}

core::Result<std::string> metadata(const std::string& root, core::Job* job)
{
    auto body = net::get(root, { "Accept: application/json" }, job);
    if (!body) {
        return core::fail(body.error());
    }
    if (!core::Json::accept(*body)) {
        return core::fail(root + " didn't send authlib-injector metadata.");
    }
    std::string encoded(body->size() * 4 / 3 + 8, '\0');
    word32 length = static_cast<word32>(encoded.size());
    if (Base64_Encode_NoNl(reinterpret_cast<const byte*>(body->data()), static_cast<word32>(body->size()),
                           reinterpret_cast<byte*>(encoded.data()), &length) != 0) {
        return core::fail("Couldn't encode the server's metadata.");
    }
    encoded.resize(length);
    return encoded;
}

core::Result<std::filesystem::path> lokiJar(core::Job& job)
{
    const auto cache = core::paths::cache() / "loki";
    auto indexText = net::cachedGet(std::string(s_lokiMeta) + "index.json", cache / "index.json", std::chrono::hours(24), &job);
    if (!indexText) {
        return core::fail("Couldn't get the list of Loki versions: " + indexText.error());
    }
    auto index = core::parseJson(*indexText, "Loki's version list");
    if (!index) {
        return core::fail(index.error());
    }
    std::string version;
    for (const auto& entry : core::value<core::Json>(*index, "versions", core::Json::array())) {
        if (version.empty() || core::value<bool>(entry, "recommended", false)) {
            version = core::value<std::string>(entry, "version");
            if (core::value<bool>(entry, "recommended", false)) {
                break;
            }
        }
    }
    if (version.empty()) {
        return core::fail("meta.unmojang.org lists no Loki version.");
    }
    auto fileText = net::cachedGet(std::string(s_lokiMeta) + version + ".json", cache / (version + ".json"), std::chrono::hours(24 * 365), &job);
    if (!fileText) {
        return core::fail("Couldn't get Loki " + version + ": " + fileText.error());
    }
    auto file = core::parseJson(*fileText, "Loki " + version);
    if (!file) {
        return core::fail(file.error());
    }
    const auto agents = core::value<core::Json>(*file, "+agents", core::Json::array());
    if (agents.empty()) {
        return core::fail("Loki " + version + " names no agent jar.");
    }
    const auto url = core::value<std::string>(agents[0], "MMC-absoluteUrl");
    // org.unmojang:Loki:2.6.7 -> org/unmojang/Loki/2.6.7/Loki-2.6.7.jar, Prism's library layout
    const auto name = core::value<std::string>(agents[0], "name");
    const auto first = name.find(':');
    const auto second = name.find(':', first + 1);
    if (url.empty() || first == std::string::npos || second == std::string::npos) {
        return core::fail("Loki " + version + " has no usable download.");
    }
    auto group = name.substr(0, first);
    std::ranges::replace(group, '.', '/');
    const auto artifact = name.substr(first + 1, second - first - 1);
    const auto artifactVersion = name.substr(second + 1);
    const auto jar = core::paths::libraries() / group / artifact / artifactVersion / (artifact + "-" + artifactVersion + ".jar");
    std::error_code error;
    if (std::filesystem::file_size(jar, error) > 0 && !error) {
        return jar;
    }
    job.step("launch", "Downloading Loki " + version);
    SKINNY_TRY(net::downloadAll({ net::Download{ .url = url, .target = jar } }, job, "Loki"));
    return jar;
}

}  // namespace game::yggdrasil
