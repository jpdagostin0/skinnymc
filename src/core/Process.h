// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "core/Result.h"

namespace core {

struct ProcessOptions {
    std::vector<std::string> argv;              ///< argv[0] is the program (a path or a name looked up in PATH)
    std::filesystem::path cwd;                  ///< empty = inherit
    std::map<std::string, std::string> env;     ///< added to / overriding the inherited environment
    std::vector<std::string> unsetEnv;          ///< removed from the inherited environment
    std::optional<std::string> stdinData;       ///< written to stdin, which is then closed
};

/// A child process with stdout and stderr read line by line on a background thread.
class Process {
   public:
    using LineHandler = std::function<void(std::string_view line, bool fromStderr)>;

    /// Starts the process; \a onLine gets every output line (without the newline), from the reader thread.
    static Result<std::unique_ptr<Process>> start(ProcessOptions options, LineHandler onLine);
    ~Process();  ///< waits for the reader thread; doesn't kill the process

    int pid() const { return m_pid; }
    bool running();
    void terminate();  ///< SIGTERM
    void kill();       ///< SIGKILL
    /// Waits until it exits and all output is delivered. The exit code, or 128 + signal number.
    int wait();

   private:
    Process() = default;
    int m_pid = -1;
    std::optional<int> m_exit;
    std::jthread m_reader;
};

/// Runs a program to the end and returns its exit code and stdout (stderr is dropped); killed after \a timeout.
Result<std::pair<int, std::string>> runCapture(ProcessOptions options, std::chrono::seconds timeout);

}  // namespace core
