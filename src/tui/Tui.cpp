// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Tui.h"

#include <ftxui/component/screen_interactive.hpp>

#include "tui/App.h"
#include "tui/Kitty.h"
#include "tui/MainView.h"

namespace tui {

int run()
{
    auto screen = ftxui::ScreenInteractive::Fullscreen();
    auto& app = App::get();
    app.attach(&screen);
    auto main = ftxui::Make<MainView>();
    app.push(main);
    main->reload();
    screen.Loop(app.root());
    kitty::clearAll();
    app.attach(nullptr);
    app.stopWorkers();
    return 0;
}

}  // namespace tui
