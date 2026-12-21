// SPDX-License-Identifier: GPL-3.0-only
#include "cli/Cli.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <functional>
#include <mutex>
#include <cstdio>
#include <stop_token>
#include <thread>

#include "cli/Printer.h"
#include "content/Import.h"
#include "instances/InstanceList.h"

namespace cli {

namespace {

volatile std::sig_atomic_t s_interrupted = 0;

extern "C" void onInterrupt(int)
{
    s_interrupted = 1;
}

/// Turns Ctrl-C into a request to stop (a signal handler may only set a flag): a watcher thread notices the flag
/// and runs \a stop. Restores the previous handler when it goes away.
class InterruptWatch {
   public:
    explicit InterruptWatch(std::function<void()> stop)
    {
        s_interrupted = 0;
        m_previous = std::signal(SIGINT, onInterrupt);
        m_thread = std::jthread([stop = std::move(stop)](std::stop_token token) {
            while (!token.stop_requested()) {
                if (s_interrupted) {
                    stop();
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        });
    }
    ~InterruptWatch()
    {
        m_thread.request_stop();
        m_thread.join();
        std::signal(SIGINT, m_previous);
    }
    InterruptWatch(const InterruptWatch&) = delete;
    InterruptWatch& operator=(const InterruptWatch&) = delete;

    static bool interrupted() { return s_interrupted != 0; }

   private:
    void (*m_previous)(int) = nullptr;
    std::jthread m_thread;
};

int fail(Printer& printer, const std::string& message)
{
    printer.finish();
    std::fprintf(stderr, "%s\n", message.c_str());
    return 1;
}

}  // namespace

int launch(const std::string& instanceId, const game::LaunchOptions& options)
{
    Printer printer;
    auto& list = instances::InstanceList::get();
    if (auto status = list.reload(); !status) {
        return fail(printer, status.error());
    }
    auto instance = list.find(instanceId);
    if (!instance) {
        return fail(printer, "There is no instance with the ID \"" + instanceId + "\".");
    }

    std::stop_source stop;
    std::mutex sessionMutex;
    std::shared_ptr<game::GameSession> session;
    InterruptWatch watch([&] {
        stop.request_stop();
        std::lock_guard lock(sessionMutex);
        if (session) {
            session->kill();
        }
    });

    core::Job job([&printer](const core::JobEvent& event) { printer.event(event); }, stop.get_token());
    auto started = game::launch(*instance, options, job, [&printer](const game::LogLine& line) {
        printer.finish();
        printer.line(line.text, line.level);
    });
    if (!started) {
        return fail(printer, InterruptWatch::interrupted() ? "Cancelled." : started.error());
    }
    printer.finish();
    {
        std::lock_guard lock(sessionMutex);
        session = std::move(*started);
        // Ctrl-C between the launch and here would have found no session to kill
        if (InterruptWatch::interrupted()) {
            session->kill();
        }
    }
    const int code = session->wait();
    printer.finish();
    if (InterruptWatch::interrupted()) {
        std::fputs("The game was stopped.\n", stderr);
        return 1;
    }
    if (code != 0) {
        std::fprintf(stderr, "The game exited with code %d.\n", code);
        return 1;
    }
    return 0;
}

int importAll(const std::vector<std::string>& sources)
{
    Printer printer;
    std::stop_source stop;
    InterruptWatch watch([&] { stop.request_stop(); });
    bool failed = false;
    for (const auto& source : sources) {
        if (stop.stop_requested()) {
            failed = true;
            break;
        }
        printer.line("Importing " + source, core::Level::Launcher);
        core::Job job([&printer](const core::JobEvent& event) { printer.event(event); }, stop.get_token());
        auto instance = content::importInstance(source, job);
        printer.finish();
        if (instance) {
            printer.line("Imported " + (*instance)->name() + " (ID " + (*instance)->id() + ").", core::Level::Launcher);
        } else {
            std::fprintf(stderr, "Couldn't import %s: %s\n", source.c_str(), instance.error().c_str());
            failed = true;
        }
    }
    return failed ? 1 : 0;
}

}  // namespace cli
