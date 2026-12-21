// SPDX-License-Identifier: GPL-3.0-only
#include "tui/GameRuns.h"

#include "tui/App.h"

namespace tui {

GameRuns& GameRuns::get()
{
    static GameRuns s_runs;
    return s_runs;
}

std::shared_ptr<GameRun> GameRuns::find(const std::string& id) const
{
    const auto it = m_runs.find(id);
    return it == m_runs.end() ? nullptr : it->second;
}

std::shared_ptr<GameRun> GameRuns::start(const std::shared_ptr<instances::Instance>& instance, const game::LaunchOptions& options)
{
    if (auto run = find(instance->id()); run && run->active) {
        return run;
    }
    auto run = std::make_shared<GameRun>();
    run->status = "Preparing…";
    m_runs[instance->id()] = run;
    App::get().spawn([run, instance, options](std::stop_token stop) {
        auto addLine = [run](game::LogLine line) { App::get().post([run, line = std::move(line)] { run->lines.push_back(line); }); };
        core::Job job(
            [addLine](const core::JobEvent& event) {
                if (event.kind != core::JobEvent::Kind::Progress) {
                    addLine({ event.text, event.kind == core::JobEvent::Kind::Log ? event.level : core::Level::Launcher });
                }
            },
            stop);
        auto session = game::launch(*instance, options, job, addLine);
        if (!session) {
            App::get().post([run, error = session.error()] {
                run->lines.push_back({ error, core::Level::Error });
                run->status = error;
                run->active = false;
            });
            return;
        }
        std::shared_ptr<game::GameSession> shared = std::move(*session);
        App::get().post([run, shared] {
            run->session = shared;
            run->status = "Running";
        });
        const int code = shared->wait();
        App::get().post([run, code] {
            run->status = "Exited with code " + std::to_string(code);
            run->lines.push_back({ run->status, core::Level::Launcher });
            run->active = false;
        });
    });
    return run;
}

bool GameRuns::kill(const std::string& id)
{
    auto run = find(id);
    if (!run || !run->active || !run->session) {
        return false;
    }
    run->session->kill();
    run->lines.push_back({ "Killing the game…", core::Level::Launcher });
    return true;
}

}  // namespace tui
