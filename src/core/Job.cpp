// SPDX-License-Identifier: GPL-3.0-only
#include "core/Job.h"

namespace core {

Job::Job(Sink sink, std::stop_token stop) : Job(std::make_shared<Shared>(), std::move(stop), {})
{
    m_shared->sink = std::move(sink);
}

Job::Job(std::shared_ptr<Shared> shared, std::stop_token stop, std::string prefix)
    : m_shared(std::move(shared)), m_stop(std::move(stop)), m_prefix(std::move(prefix))
{}

void Job::emit(JobEvent event)
{
    std::lock_guard lock(m_shared->mutex);
    if (m_shared->sink) {
        m_shared->sink(event);
    }
}

void Job::step(const std::string& key, std::string text)
{
    emit({ JobEvent::Kind::Step, m_prefix + key, std::move(text) });
}

void Job::log(Level level, std::string text)
{
    emit({ JobEvent::Kind::Log, {}, std::move(text), level });
}

void Job::progress(std::int64_t done, std::int64_t total)
{
    emit({ JobEvent::Kind::Progress, m_prefix, {}, Level::Info, done, total });
}

Job Job::child(const std::string& prefix)
{
    return Job(m_shared, m_stop, m_prefix + prefix + "/");
}

std::string_view levelName(Level level)
{
    switch (level) {
        case Level::Debug: return "debug";
        case Level::Info: return "info";
        case Level::Warning: return "warning";
        case Level::Error: return "error";
        case Level::Fatal: return "fatal";
        case Level::Launcher: return "launcher";
    }
    return "info";
}

}  // namespace core
