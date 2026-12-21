// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

#include <ftxui/component/component.hpp>

#include "core/Job.h"
#include "core/Result.h"

namespace tui {

/// What a Job reported so far: one line per step key (updated in place) and plain log lines, in order.
struct JobLog {
    struct Line {
        std::string text;
        core::Level level = core::Level::Info;
    };
    std::vector<Line> lines;
    std::map<std::string, std::size_t> stepLines;
    std::int64_t done = 0;
    std::int64_t total = 0;

    void apply(const core::JobEvent& event);
};

/// The busy view: a title, a progress bar and the job's steps below it. The work runs on a worker; when it
/// ends the view shows the result, and Enter/Esc closes it (calling \a onClose with the result). Esc while
/// running cancels.
ftxui::Component jobView(const std::string& title, std::function<core::Status(core::Job&)> work,
                         std::function<void(const core::Status&)> onClose = {});

}  // namespace tui
