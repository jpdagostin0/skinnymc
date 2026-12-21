// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>

#include "core/Log.h"

namespace core {

/// One thing a Job reports. Step: `key` names a line that later Step events with the same key replace (e.g.
/// "Downloading 12/240"). Log: a plain line. Progress: `done`/`total` (total 0 = unknown).
struct JobEvent {
    enum class Kind { Step, Log, Progress };
    Kind kind;
    std::string key;
    std::string text;
    Level level = Level::Info;
    std::int64_t done = 0;
    std::int64_t total = 0;
};

/// Progress and cancellation for long-running work. Thread-safe: any thread may report; events go to the sink
/// (set by the UI or CLI) in order, under a lock. The sink must be quick and must not call back into the Job.
class Job {
   public:
    using Sink = std::function<void(const JobEvent&)>;

    explicit Job(Sink sink = {}, std::stop_token stop = {});

    void step(const std::string& key, std::string text);
    void log(Level level, std::string text);
    void info(std::string text) { log(Level::Info, std::move(text)); }
    void warn(std::string text) { log(Level::Warning, std::move(text)); }
    void progress(std::int64_t done, std::int64_t total);

    bool cancelled() const { return m_stop.stop_requested(); }
    std::stop_token stopToken() const { return m_stop; }

    /// A Job reporting into this one; its step keys get \a prefix so nested work doesn't clash.
    Job child(const std::string& prefix);

   private:
    struct Shared {
        std::mutex mutex;
        Sink sink;
    };
    Job(std::shared_ptr<Shared> shared, std::stop_token stop, std::string prefix);
    void emit(JobEvent event);

    std::shared_ptr<Shared> m_shared;
    std::stop_token m_stop;
    std::string m_prefix;
};

}  // namespace core
