// SPDX-License-Identifier: GPL-3.0-only
#include "tui/App.h"

#include "tui/Kitty.h"

namespace tui {

namespace {

/// Shows the top of the stack; the kitty pictures of a frame are sent once the frame is on the terminal.
class Root : public ftxui::ComponentBase {
   public:
    explicit Root(std::vector<ftxui::Component>& stack) : m_stack(stack) {}

    ftxui::Element OnRender() override
    {
        kitty::beginFrame();
        auto element = m_stack.empty() ? ftxui::text("") : m_stack.back()->Render();
        App::get().afterFrame([] { kitty::endFrame(); });
        return element;
    }

    bool OnEvent(ftxui::Event event) override
    {
        if (m_stack.empty()) {
            return false;
        }
        // the view may pop itself while handling the event
        auto top = m_stack.back();
        return top->OnEvent(event);
    }

    bool Focusable() const override { return true; }

   private:
    std::vector<ftxui::Component>& m_stack;
};

}  // namespace

App& App::get()
{
    static App s_app;
    return s_app;
}

void App::push(ftxui::Component view)
{
    m_stack.push_back(std::move(view));
}

void App::pop()
{
    if (!m_stack.empty()) {
        m_stack.pop_back();
    }
    if (m_stack.empty()) {
        quit();
    }
}

void App::replace(ftxui::Component view)
{
    if (!m_stack.empty()) {
        m_stack.pop_back();
    }
    m_stack.push_back(std::move(view));
}

void App::post(std::function<void()> task)
{
    if (m_closed) {
        return;
    }
    if (auto* screen = m_screen.load()) {
        screen->Post([task = std::move(task), screen] {
            task();
            // a closure alone doesn't invalidate the frame
            screen->PostEvent(ftxui::Event::Custom);
        });
    } else {
        task();
    }
}

void App::afterFrame(std::function<void()> task)
{
    if (auto* screen = m_screen.load()) {
        screen->Post(std::move(task));
    }
}

void App::redraw()
{
    if (auto* screen = m_screen.load()) {
        screen->PostEvent(ftxui::Event::Custom);
    }
}

void App::spawn(std::function<void(std::stop_token)> work)
{
    std::lock_guard lock(m_workerMutex);
    m_workers.emplace_back(std::move(work));
}

void App::quit()
{
    if (auto* screen = m_screen.load()) {
        screen->Exit();
    }
}

ftxui::Component App::root()
{
    return ftxui::Make<Root>(m_stack);
}

void App::stopWorkers()
{
    m_closed = true;
    std::lock_guard lock(m_workerMutex);
    // a worker may be waiting for a game or a slow server; the process ends without waiting for it
    for (auto& worker : m_workers) {
        worker.request_stop();
        worker.detach();
    }
    m_workers.clear();
}

}  // namespace tui
