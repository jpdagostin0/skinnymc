// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Dialogs.h"

#include "tui/App.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

class PromptView : public ComponentBase {
   public:
    PromptView(std::string title, std::string label, std::string initial, std::function<void(const std::string&)> accepted, bool secret)
        : m_title(std::move(title)), m_label(std::move(label)), m_value(std::move(initial)), m_accepted(std::move(accepted))
    {
        InputOption option;
        option.multiline = false;
        option.password = secret;
        option.cursor_position = static_cast<int>(m_value.size());
        m_input = Input(&m_value, option);
        Add(m_input);
    }

    Element OnRender() override
    {
        return vbox({ header(m_title), separator(), text(""), hbox({ text(" " + m_label + " "), m_input->Render() | underlined | flex }),
                      filler(), separator(), footer({ { "Enter", "OK" }, { "Esc", "cancel" } }) });
    }

    bool OnEvent(Event event) override
    {
        if (event == Event::Escape) {
            App::get().pop();
            return true;
        }
        if (event == Event::Return) {
            auto accepted = m_accepted;
            auto value = m_value;
            App::get().pop();
            accepted(value);
            return true;
        }
        return m_input->OnEvent(event);
    }

   private:
    std::string m_title;
    std::string m_label;
    std::string m_value;
    std::function<void(const std::string&)> m_accepted;
    Component m_input;
};

class MenuView : public ComponentBase {
   public:
    MenuView(std::string title, std::vector<Choice> choices) : m_title(std::move(title)), m_choices(std::move(choices)) {}

    Element OnRender() override
    {
        Elements rows;
        for (std::size_t i = 0; i < m_choices.size(); ++i) {
            const auto& choice = m_choices[i];
            rows.push_back(hbox({ text(" " + choice.label) | flex, text(choice.key + " ") | color(Color::BlueLight) }) |
                           highlight(static_cast<int>(i) == m_current, true));
        }
        return vbox({ header(m_title), separator(), vbox(std::move(rows)) | size(WIDTH, LESS_THAN, 60), filler(), separator(),
                      footer({ { "Enter", "choose" }, { "Esc", "back" } }) });
    }

    bool OnEvent(Event event) override
    {
        if (moveCursor(event, m_current, static_cast<int>(m_choices.size()), 10)) {
            return true;
        }
        if (event == Event::Escape || (event.is_character() && event.character() == "q")) {
            App::get().pop();
            return true;
        }
        for (std::size_t i = 0; i < m_choices.size(); ++i) {
            if (event == Event::Return ? static_cast<int>(i) == m_current : (!m_choices[i].key.empty() && isKey(event, m_choices[i].key))) {
                auto action = m_choices[i].action;
                App::get().pop();
                action();
                return true;
            }
        }
        return false;
    }

    bool Focusable() const override { return true; }

   private:
    std::string m_title;
    std::vector<Choice> m_choices;
    int m_current = 0;
};

}  // namespace

Component promptView(const std::string& title, const std::string& label, const std::string& initial,
                     std::function<void(const std::string&)> accepted, bool secret)
{
    return Make<PromptView>(title, label, initial, std::move(accepted), secret);
}

Component confirmView(const std::string& title, const std::string& question, std::function<void()> confirmed)
{
    return Make<MenuView>(title + ": " + question, std::vector<Choice>{ { "Yes", "y", std::move(confirmed) }, { "No", "n", [] {} } });
}

Component messageView(const std::string& title, const std::string& message)
{
    return Renderer([title, message] {
               return vbox({ header(title), separator(), paragraph(" " + message), filler(), separator(), footer({ { "Enter", "close" } }) });
           }) |
           CatchEvent([](Event event) {
               if (event == Event::Return || event == Event::Escape) {
                   App::get().pop();
                   return true;
               }
               return false;
           });
}

Component menuView(const std::string& title, std::vector<Choice> choices)
{
    return Make<MenuView>(title, std::move(choices));
}

}  // namespace tui
