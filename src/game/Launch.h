// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/Job.h"
#include "core/Log.h"
#include "core/Process.h"
#include "core/Result.h"
#include "instances/Instance.h"

namespace game {

struct LaunchOptions {
    std::string account;      ///< account name to use; empty = the active account
    std::string offlineName;  ///< play as this name (an account isn't needed); overrides account
    std::string server;       ///< "host[:port]" to join; empty = the instance's JoinServerOnLaunchAddress if enabled
    std::string world;        ///< singleplayer world folder name to open
};

struct LogLine {
    std::string text;
    core::Level level = core::Level::Info;
};

/// A running game.
class GameSession {
   public:
    virtual ~GameSession() = default;
    virtual int pid() const = 0;
    virtual bool running() = 0;
    virtual void kill() = 0;  ///< SIGTERM, then SIGKILL after 5 s
    virtual int wait() = 0;   ///< exit code; also records play time in the instance
};

/// Prepares and starts \a instance: resolves its components, downloads game files, picks/downloads Java,
/// extracts natives, writes the launch script for the embedded NewLaunch.jar (Prism's format: mainClass, param,
/// windowTitle, windowParams, traits, serverAddress/Port, worldName, launcher onesix|standard ...) and starts
/// java with the memory, JVM arguments and environment from the instance's settings. Progress goes to \a job;
/// every line the game prints goes to \a onLine with a level (log4j levels / Prism's "!![level]!" markers /
/// stderr = Error), from a reader thread. Returns once the process runs.
core::Result<std::unique_ptr<GameSession>> launch(instances::Instance& instance, const LaunchOptions& options, core::Job& job,
                                                  std::function<void(const LogLine&)> onLine);

}  // namespace game
