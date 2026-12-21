// SPDX-License-Identifier: GPL-3.0-only
#include "cli/Printer.h"

#include <cstdio>

#include <unistd.h>

namespace cli {

std::string levelColour(core::Level level)
{
    switch (level) {
        case core::Level::Debug: return "\x1b[2m";
        case core::Level::Warning: return "\x1b[33m";
        case core::Level::Error: return "\x1b[31m";
        case core::Level::Fatal: return "\x1b[1;31m";
        case core::Level::Launcher: return "\x1b[36m";
        case core::Level::Info: break;
    }
    return {};
}

Printer::Printer() : m_terminal(isatty(STDOUT_FILENO) == 1) {}

void Printer::event(const core::JobEvent& event)
{
    std::lock_guard lock(m_mutex);
    switch (event.kind) {
        case core::JobEvent::Kind::Step:
            if (m_terminal) {
                std::fprintf(stdout, "\r\x1b[2K%s", event.text.c_str());
                std::fflush(stdout);
                m_stepPending = true;
            } else {
                writeLine(event.text, core::Level::Launcher);
            }
            break;
        case core::JobEvent::Kind::Log: writeLine(event.text, event.level); break;
        case core::JobEvent::Kind::Progress: break;
    }
}

void Printer::line(const std::string& text, core::Level level)
{
    std::lock_guard lock(m_mutex);
    writeLine(text, level);
}

void Printer::finish()
{
    std::lock_guard lock(m_mutex);
    if (m_stepPending) {
        std::fputc('\n', stdout);
        std::fflush(stdout);
        m_stepPending = false;
    }
}

void Printer::writeLine(const std::string& text, core::Level level)
{
    // a log line replaces the step line; the next step starts a new one
    if (m_stepPending) {
        std::fputs("\r\x1b[2K", stdout);
        m_stepPending = false;
    }
    const std::string colour = m_terminal ? levelColour(level) : std::string();
    std::fprintf(stdout, "%s%s%s\n", colour.c_str(), text.c_str(), colour.empty() ? "" : "\x1b[0m");
    std::fflush(stdout);
}

}  // namespace cli
