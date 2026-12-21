// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <mutex>
#include <string>

#include "core/Job.h"
#include "core/Log.h"

namespace cli {

/// Writes job progress and log lines to the terminal. On a terminal, steps share one line that is rewritten
/// in place and log lines are coloured by level; otherwise every step and line is a plain line. Thread-safe.
class Printer {
   public:
    Printer();

    void event(const core::JobEvent& event);
    void line(const std::string& text, core::Level level);
    /// Ends a pending step line.
    void finish();
    bool terminal() const { return m_terminal; }

   private:
    void writeLine(const std::string& text, core::Level level);
    std::mutex m_mutex;
    bool m_terminal;
    bool m_stepPending = false;
};

/// The ANSI colour sequence for \a level ("" for plain info).
std::string levelColour(core::Level level);

}  // namespace cli
