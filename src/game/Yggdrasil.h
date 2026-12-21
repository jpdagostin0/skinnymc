// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "core/Job.h"
#include "core/Result.h"

/// The Yggdrasil protocol as authlib-injector servers speak it (Ely.by, Drasl, ...), like Fjord Launcher's
/// YggdrasilStep, and the Loki agent that points the game at such a server.
namespace game::yggdrasil {

struct Login {
    std::string accessToken;
    std::string clientToken;
    std::string id;  ///< the player's UUID, 32 hex digits
    std::string name;
};

/// \a location resolved against \a base like a browser does (absolute, "//host...", "/path" or relative).
std::string resolveUrl(const std::string& base, const std::string& location);
/// See accounts::apiRoot.
core::Result<std::string> apiRoot(const std::string& server, core::Job* job);
/// POST <root>/authserver/authenticate. With several players on the account, the one named \a userName is
/// picked (and selected with a refresh, as the authlib-injector launcher spec asks), else it fails listing them.
core::Result<Login> authenticate(const std::string& root, const std::string& userName, const std::string& password,
                                 const std::string& clientToken, core::Job* job);
/// POST <root>/authserver/validate: whether the token still works. Fails only when the server can't be reached.
core::Result<bool> validate(const std::string& root, const Login& login, core::Job* job);
/// POST <root>/authserver/refresh: a new token, or none when the server refuses (the login has expired).
core::Result<std::optional<Login>> refresh(const std::string& root, const Login& login, core::Job* job);
/// The server's API metadata (GET <root>), base64-encoded for -Dauthlibinjector.yggdrasil.prefetched.
core::Result<std::string> metadata(const std::string& root, core::Job* job);
/// The recommended Loki agent jar from meta.unmojang.org, downloaded into <data>/libraries when missing.
core::Result<std::filesystem::path> lokiJar(core::Job& job);

}  // namespace game::yggdrasil
