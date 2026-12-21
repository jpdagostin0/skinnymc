// SPDX-License-Identifier: GPL-3.0-only
#include "tui/LogView.h"

#include <algorithm>

#include "tui/App.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

class LogViewImpl : public ComponentBase {
   public:
    LogViewImpl(std::string id, std::string title, std::shared_ptr<GameRun> run)
        : m_id(std::move(id)), m_title(std::move(title)), m_run(std::move(run))
    {}

    Element OnRender() override
    {
        const int count = static_cast<int>(m_run->lines.size());
        const int height = std::max(1, m_box.y_max - m_box.y_min + 1);
        const int last = m_follow ? count : std::min(count, m_bottom);
        const int first = std::max(0, last - height);
        Elements lines;
        for (int i = first; i < last; ++i) {
            const auto& line = m_run->lines[static_cast<std::size_t>(i)];
            lines.push_back(text(line.text) | levelStyle(line.level));
        }
        lines.push_back(filler());
        return vbox({ header("Log: " + m_title, m_run->status + (m_follow ? "" : " · scrolled")), separator(),
                      vbox(std::move(lines)) | flex | reflect(m_box), separator(),
                      footer({ { "↑↓ PgUp PgDn", "scroll" }, { "End", "follow" }, { "k", "kill" }, { "Esc", "back" } }) });
    }

    bool OnEvent(Event event) override
    {
        const int count = static_cast<int>(m_run->lines.size());
        const int height = std::max(1, m_box.y_max - m_box.y_min + 1);
        int bottom = m_follow ? count : m_bottom;
        if (event == Event::Escape || isKey(event, "q")) {
            App::get().pop();
        } else if (isKey(event, "k")) {
            GameRuns::get().kill(m_id);
        } else if (event == Event::End) {
            m_follow = true;
        } else if (event == Event::ArrowUp || event == Event::PageUp || event == Event::Home) {
            bottom = event == Event::Home ? std::min(count, height) : bottom - (event == Event::ArrowUp ? 1 : height);
            m_bottom = std::max(std::min(count, height), bottom);
            m_follow = m_bottom >= count;
        } else if (event == Event::ArrowDown || event == Event::PageDown) {
            m_bottom = bottom + (event == Event::ArrowDown ? 1 : height);
            m_follow = m_bottom >= count;
        } else {
            return false;
        }
        return true;
    }

    bool Focusable() const override { return true; }

   private:
    std::string m_id;
    std::string m_title;
    std::shared_ptr<GameRun> m_run;
    bool m_follow = true;
    int m_bottom = 0;
    Box m_box;
};

}  // namespace

Component logView(const std::string& instanceId, const std::string& title, std::shared_ptr<GameRun> run)
{
    return Make<LogViewImpl>(instanceId, title, std::move(run));
}

}  // namespace tui
