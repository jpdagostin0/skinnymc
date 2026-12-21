// SPDX-License-Identifier: GPL-3.0-only
#include "core/Process.h"

#include <array>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <mutex>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace core {

namespace {

std::vector<std::string> buildEnvironment(const ProcessOptions& options)
{
    std::map<std::string, std::string> env;
    for (char** e = environ; *e; ++e) {
        std::string_view entry(*e);
        const auto eq = entry.find('=');
        if (eq != std::string_view::npos) {
            env[std::string(entry.substr(0, eq))] = std::string(entry.substr(eq + 1));
        }
    }
    for (const auto& name : options.unsetEnv) {
        env.erase(name);
    }
    for (const auto& [name, value] : options.env) {
        env[name] = value;
    }
    std::vector<std::string> out;
    for (const auto& [name, value] : env) {
        out.push_back(name + "=" + value);
    }
    return out;
}

void readLines(int outFd, int errFd, const Process::LineHandler& onLine)
{
    std::array<pollfd, 2> fds{ { { outFd, POLLIN, 0 }, { errFd, POLLIN, 0 } } };
    std::array<std::string, 2> pending;
    std::array<char, 8192> buffer;
    int open = 2;
    while (open > 0) {
        if (poll(fds.data(), fds.size(), -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        for (std::size_t i = 0; i < fds.size(); ++i) {
            if (fds[i].fd < 0 || !(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) {
                continue;
            }
            const auto got = read(fds[i].fd, buffer.data(), buffer.size());
            if (got <= 0) {
                if (!pending[i].empty() && onLine) {
                    onLine(pending[i], i == 1);
                }
                pending[i].clear();
                close(fds[i].fd);
                fds[i].fd = -1;
                --open;
                continue;
            }
            pending[i].append(buffer.data(), static_cast<std::size_t>(got));
            std::size_t start = 0;
            for (std::size_t nl; (nl = pending[i].find('\n', start)) != std::string::npos; start = nl + 1) {
                std::string_view line(pending[i].data() + start, nl - start);
                if (!line.empty() && line.back() == '\r') {
                    line.remove_suffix(1);
                }
                if (onLine) {
                    onLine(line, i == 1);
                }
            }
            pending[i].erase(0, start);
        }
    }
}

}  // namespace

Result<std::unique_ptr<Process>> Process::start(ProcessOptions options, LineHandler onLine)
{
    if (options.argv.empty()) {
        return fail("No program to run.");
    }
    int out[2], err[2], in[2];
    if (pipe2(out, O_CLOEXEC) || pipe2(err, O_CLOEXEC) || pipe2(in, O_CLOEXEC)) {
        return fail(std::string("Couldn't create pipes: ") + std::strerror(errno) + ".");
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, in[0], 0);
    posix_spawn_file_actions_adddup2(&actions, out[1], 1);
    posix_spawn_file_actions_adddup2(&actions, err[1], 2);
    if (!options.cwd.empty()) {
        posix_spawn_file_actions_addchdir_np(&actions, options.cwd.c_str());
    }
    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);
    // its own process group, so terminal signals (Ctrl-C) for the launcher don't hit the game
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&attributes, 0);

    std::vector<char*> argv;
    for (auto& arg : options.argv) {
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);
    auto envStrings = buildEnvironment(options);
    std::vector<char*> envp;
    for (auto& entry : envStrings) {
        envp.push_back(entry.data());
    }
    envp.push_back(nullptr);

    pid_t pid = -1;
    const int rc = posix_spawnp(&pid, argv[0], &actions, &attributes, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);
    close(in[0]);
    close(out[1]);
    close(err[1]);
    if (rc != 0) {
        close(in[1]);
        close(out[0]);
        close(err[0]);
        return fail("Couldn't start " + options.argv[0] + ": " + std::strerror(rc) + ".");
    }
    if (options.stdinData) {
        const std::string& data = *options.stdinData;
        std::size_t written = 0;
        while (written < data.size()) {
            const auto n = write(in[1], data.data() + written, data.size() - written);
            if (n < 0 && errno == EINTR) {
                continue;
            }
            if (n <= 0) {
                break;
            }
            written += static_cast<std::size_t>(n);
        }
    }
    close(in[1]);

    auto process = std::unique_ptr<Process>(new Process());
    process->m_pid = pid;
    process->m_reader = std::jthread([outFd = out[0], errFd = err[0], onLine = std::move(onLine)] { readLines(outFd, errFd, onLine); });
    return process;
}

Process::~Process()
{
    if (m_reader.joinable()) {
        m_reader.join();
    }
}

bool Process::running()
{
    if (m_exit) {
        return false;
    }
    int status = 0;
    if (waitpid(m_pid, &status, WNOHANG) == m_pid) {
        m_exit = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        return false;
    }
    return true;
}

void Process::terminate()
{
    if (running()) {
        ::kill(m_pid, SIGTERM);
    }
}

void Process::kill()
{
    if (running()) {
        ::kill(m_pid, SIGKILL);
    }
}

int Process::wait()
{
    if (!m_exit) {
        int status = 0;
        while (waitpid(m_pid, &status, 0) < 0 && errno == EINTR) {
        }
        m_exit = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }
    if (m_reader.joinable()) {
        m_reader.join();
    }
    return *m_exit;
}

Result<std::pair<int, std::string>> runCapture(ProcessOptions options, std::chrono::seconds timeout)
{
    auto output = std::make_shared<std::string>();
    auto mutex = std::make_shared<std::mutex>();
    auto process = Process::start(std::move(options), [output, mutex](std::string_view line, bool fromStderr) {
        if (!fromStderr) {
            std::lock_guard lock(*mutex);
            output->append(line);
            output->push_back('\n');
        }
    });
    if (!process) {
        return fail(process.error());
    }
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while ((*process)->running()) {
        if (std::chrono::steady_clock::now() > deadline) {
            (*process)->kill();
            (*process)->wait();
            return fail("The program didn't finish within " + std::to_string(timeout.count()) + " seconds.");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const int code = (*process)->wait();
    std::lock_guard lock(*mutex);
    return std::pair{ code, *output };
}

}  // namespace core
