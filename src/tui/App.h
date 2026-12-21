// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <functional>
#include <list>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>

namespace tui {

/// The interface's state shared by all screens: a stack of full-screen views (the top one is shown and gets
/// the keys), the hand-over of results from worker threads to the UI thread, and the workers themselves.
class App {
   public:
    static App& get();

    void push(ftxui::Component view);
    void pop();
    /// Replaces the top view.
    void replace(ftxui::Component view);
    std::size_t depth() const { return m_stack.size(); }

    /// Runs \a task on the UI thread (directly when no screen is running, as in tests). Any thread.
    void post(std::function<void()> task);
    /// Runs \a task on the UI thread after the current frame is on the terminal, without drawing another one.
    void afterFrame(std::function<void()> task);
    /// Draws a new frame soon. Any thread.
    void redraw();
    /// Runs \a work on a worker thread; it should give up when its stop token says so.
    void spawn(std::function<void(std::stop_token)> work);
    void quit();

    /// The component the screen loop runs: shows and forwards events to the top view.
    ftxui::Component root();
    void attach(ftxui::ScreenInteractive* screen) { m_screen = screen; }
    /// Asks every worker to stop, without waiting for them; nothing they post afterwards runs.
    void stopWorkers();

   private:
    App() = default;
    std::vector<ftxui::Component> m_stack;
    std::atomic<ftxui::ScreenInteractive*> m_screen = nullptr;
    std::atomic<bool> m_closed = false;
    std::mutex m_workerMutex;
    std::list<std::jthread> m_workers;
};

}  // namespace tui
