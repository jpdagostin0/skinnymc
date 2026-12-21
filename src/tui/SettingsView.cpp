// SPDX-License-Identifier: GPL-3.0-only
#include <vector>

#include "core/Config.h"
#include "game/Java.h"
#include "tui/View.h"
#include "tui/App.h"
#include "tui/Dialogs.h"
#include "tui/Views.h"
#include "tui/Widgets.h"

namespace tui {

using namespace ftxui;

namespace {

struct Field {
    std::string label;
    std::string key;
    std::string group;  ///< the instance's Override* flag
};

const std::vector<Field>& fields()
{
    static const std::vector<Field> s_fields = {
        { "Minimum memory (MiB)", "MinMemAlloc", "OverrideMemory" },  { "Maximum memory (MiB)", "MaxMemAlloc", "OverrideMemory" },
        { "Java path", "JavaPath", "OverrideJavaLocation" },          { "JVM arguments", "JvmArgs", "OverrideJavaArgs" },
        { "Window width", "MinecraftWinWidth", "OverrideWindow" },   { "Window height", "MinecraftWinHeight", "OverrideWindow" },
    };
    return s_fields;
}

class SettingsView : public View {
   public:
    explicit SettingsView(std::shared_ptr<instances::Instance> instance) : m_instance(std::move(instance)) {}

    Element OnRender() override
    {
        Elements rows;
        for (std::size_t i = 0; i < fields().size(); ++i) {
            const auto& field = fields()[i];
            const bool overridden = !m_instance || m_instance->config().getBool(field.group);
            std::string value = value_(field.key);
            if (value.empty()) {
                value = "(automatic)";
            }
            rows.push_back(hbox({ text(" " + field.label) | size(WIDTH, EQUAL, 24), text(value) | flex,
                                  text(overridden ? "" : "global ") | dim }) |
                           highlight(static_cast<int>(i) == m_current, Focused()));
        }
        KeyHints keys = { { "Enter", "change" }, { "j", "detect Java" } };
        if (m_instance) {
            keys.push_back({ "g", "use global" });
        }
        keys.push_back({ "Esc", "back" });
        return vbox({ m_embedded ? text("") : header(m_instance ? "Settings: " + m_instance->name() : "Global settings"), vbox(std::move(rows)), filler(),
                      m_message.empty() ? text("") : paragraph(" " + m_message), m_embedded ? text("") : separator(), footer(keys) }) |
               flex;
    }

    bool OnEvent(Event event) override
    {
        if (moveCursor(event, m_current, static_cast<int>(fields().size()), 10)) {
            return true;
        }
        const auto& field = fields()[static_cast<std::size_t>(m_current)];
        if (event == Event::Escape || (!m_embedded && isKey(event, "q"))) {
            App::get().pop();
        } else if (event == Event::Return) {
            App::get().push(promptView(field.label, field.label + ":", value_(field.key), [this, field](const std::string& value) { set(field.key, value); }));
        } else if (isKey(event, "g") && m_instance) {
            m_instance->clearOverride(field.group);
        } else if (isKey(event, "j")) {
            detectJava();
        } else {
            return false;
        }
        return true;
    }

    bool Focusable() const override { return true; }
    void setEmbedded() { m_embedded = true; }

   private:
    std::string value_(const std::string& key) const { return m_instance ? m_instance->setting(key) : core::globalConfig().getString(key); }

    void set(const std::string& key, const std::string& value)
    {
        if (m_instance) {
            m_instance->setOverride(key, value);
        } else {
            core::globalConfig().set(key, value);
        }
    }

    void detectJava()
    {
        m_message = "Looking for Java installations…";
        auto weak = weak_from_this();
        App::get().spawn([weak](std::stop_token stop) {
            core::Job job({}, stop);
            auto installs = game::java::findAll(job);
            App::get().post([weak, installs = std::move(installs)] {
                auto self = std::static_pointer_cast<SettingsView>(weak.lock());
                if (!self) {
                    return;
                }
                if (installs.empty()) {
                    self->m_message = "No working Java installation was found.";
                    return;
                }
                self->m_message.clear();
                std::vector<Choice> choices;
                for (const auto& install : installs) {
                    choices.push_back({ install.version + " " + install.arch + "  " + install.path.string(), "",
                                        [weak, path = install.path.string()] {
                                            if (auto self = std::static_pointer_cast<SettingsView>(weak.lock())) {
                                                self->set("JavaPath", path);
                                            }
                                        } });
                }
                App::get().push(menuView("Pick a Java", std::move(choices)));
            });
        });
    }

    std::shared_ptr<instances::Instance> m_instance;
    int m_current = 0;
    bool m_embedded = false;
    std::string m_message;
};

}  // namespace

Component settingsView(std::shared_ptr<instances::Instance> instance)
{
    return Make<SettingsView>(std::move(instance));
}

Component settingsPage(std::shared_ptr<instances::Instance> instance)
{
    auto view = Make<SettingsView>(std::move(instance));
    view->setEmbedded();
    return view;
}

}  // namespace tui
