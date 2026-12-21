// SPDX-License-Identifier: GPL-3.0-only
#include "tui/JobView.h"

#include <mutex>

#include "tui/App.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

void JobLog::apply(const core::JobEvent& event)
{
    switch (event.kind) {
        case core::JobEvent::Kind::Step:
            if (const auto it = stepLines.find(event.key); it != stepLines.end()) {
                lines[it->second].text = event.text;
            } else {
                stepLines.emplace(event.key, lines.size());
                lines.push_back({ event.text, core::Level::Info });
            }
            break;
        case core::JobEvent::Kind::Log: lines.push_back({ event.text, event.level }); break;
        case core::JobEvent::Kind::Progress:
            done = event.done;
            total = event.total;
            break;
    }
}

namespace {

class JobViewImpl : public ComponentBase {
   public:
    struct State {
        JobLog log;
        bool finished = false;
        core::Status result;
        std::stop_source stop;
    };

    JobViewImpl(std::string title, std::function<void(const core::Status&)> onClose)
        : m_title(std::move(title)), m_onClose(std::move(onClose)), m_state(std::make_shared<State>())
    {}

    void start(std::function<core::Status(core::Job&)> work)
    {
        auto state = m_state;
        App::get().spawn([state, work = std::move(work)](std::stop_token) {
            core::Job job([state](const core::JobEvent& event) { App::get().post([state, event] { state->log.apply(event); }); },
                          state->stop.get_token());
            auto result = work(job);
            App::get().post([state, result = std::move(result)] {
                state->finished = true;
                state->result = result;
            });
        });
    }

    Element OnRender() override
    {
        const auto& log = m_state->log;
        Elements lines;
        for (const auto& line : log.lines) {
            lines.push_back(paragraph(line.text) | levelStyle(line.level));
        }
        Element status;
        KeyHints keys;
        if (!m_state->finished) {
            status = text(m_state->stop.stop_requested() ? " Cancelling…" : " Working…");
            keys = { { "Esc", "cancel" } };
        } else if (m_state->result) {
            status = text(" Done.") | color(Color::Green);
            keys = { { "Enter", "close" } };
        } else {
            status = paragraph(" " + m_state->result.error()) | color(Color::Red);
            keys = { { "Enter", "close" } };
        }
        const float ratio = log.total > 0 ? static_cast<float>(log.done) / static_cast<float>(log.total) : (m_state->finished ? 1.F : 0.F);
        return vbox({ header(m_title), separator(), hbox({ text(" "), gauge(ratio) | flex, text(" ") }), status,
                      vbox(std::move(lines)) | focusPositionRelative(0, 1) | frame | flex, separator(), footer(keys) });
    }

    bool OnEvent(Event event) override
    {
        if (event != Event::Escape && event != Event::Return) {
            return false;
        }
        if (!m_state->finished) {
            if (event == Event::Escape) {
                m_state->stop.request_stop();
            }
            return true;
        }
        auto onClose = m_onClose;
        auto result = m_state->result;
        App::get().pop();
        if (onClose) {
            onClose(result);
        }
        return true;
    }

    bool Focusable() const override { return true; }

   private:
    std::string m_title;
    std::function<void(const core::Status&)> m_onClose;
    std::shared_ptr<State> m_state;
};

}  // namespace

Component jobView(const std::string& title, std::function<core::Status(core::Job&)> work, std::function<void(const core::Status&)> onClose)
{
    auto view = Make<JobViewImpl>(title, std::move(onClose));
    view->start(std::move(work));
    return view;
}

}  // namespace tui
