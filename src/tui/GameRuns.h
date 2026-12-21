// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "game/Launch.h"
#include "instances/Instance.h"

namespace tui {

/// A launch of an instance from the interface: its log (job steps and the game's lines) and the process.
/// Only touched on the UI thread; workers hand their results over with App::post.
struct GameRun {
    std::vector<game::LogLine> lines;
    std::shared_ptr<game::GameSession> session;
    bool active = true;  ///< preparing or running
    std::string status;  ///< "Preparing…", "Running", "Exited with code 0", the error
};

/// The launches of this session by instance id (the newest per instance).
class GameRuns {
   public:
    static GameRuns& get();

    std::shared_ptr<GameRun> find(const std::string& id) const;
    /// Starts \a instance (unless it is already active) and returns its run.
    std::shared_ptr<GameRun> start(const std::shared_ptr<instances::Instance>& instance, const game::LaunchOptions& options);
    /// Stops the game of \a id if it runs; false if there is none.
    bool kill(const std::string& id);

   private:
    std::map<std::string, std::shared_ptr<GameRun>> m_runs;
};

}  // namespace tui
