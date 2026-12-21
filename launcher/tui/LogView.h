// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QUuid>

#include <deque>
#include <functional>

#include <Tui/ZColor.h>
#include <Tui/ZWidget.h>

class Task;

/// Coloured lines, newest at the bottom. Follows the end unless scrolled up (arrows, PgUp/PgDn, Home/End).
class LogView : public Tui::ZWidget {
   public:
    explicit LogView(Tui::ZWidget* parent = nullptr);

    /// Adds a line; a line with the same non-null \a key is replaced instead (e.g. one line per running download).
    void add(const QString& text, Tui::ZColor color = Tui::ZColor::defaultColor(), const QUuid& key = {});
    void clear();
    /// Progress shown as a bar above the lines; negative hides it.
    void setProgress(float progress);
    /// Follows \a task: its progress and what its steps are doing.
    void watch(Task* task);

    /// Starts \a task with its log in a dialog over \a parent, which closes when the task succeeds.
    static void runInDialog(Tui::ZWidget* parent, const QString& title, Task* task, std::function<void(bool ok)> finished);

   protected:
    void paintEvent(Tui::ZPaintEvent* event) override;
    void keyEvent(Tui::ZKeyEvent* event) override;

   private:
    struct Line {
        QString text;
        Tui::ZColor color;
        QUuid key;
    };
    std::deque<Line> m_lines;
    int m_scroll = 0;  // lines scrolled up from the end
    float m_progress = -1;
};
