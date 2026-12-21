// SPDX-License-Identifier: GPL-3.0-only
#include "tui/LogView.h"

#include <algorithm>
#include <cmath>

#include <QPointer>

#include <Tui/ZDialog.h>
#include <Tui/ZPainter.h>
#include <Tui/ZVBoxLayout.h>

#include "tasks/Task.h"

namespace {
constexpr std::size_t s_maxLines = 20000;
}

LogView::LogView(Tui::ZWidget* parent) : Tui::ZWidget(parent)
{
    setFocusPolicy(Tui::StrongFocus);
    setSizePolicyH(Tui::SizePolicy::Expanding);
    setSizePolicyV(Tui::SizePolicy::Expanding);
}

void LogView::add(const QString& text, Tui::ZColor color, const QUuid& key)
{
    QString clean = text;
    clean.replace('\t', "    ");
    for (auto& c : clean) {
        if (c.unicode() < 0x20) {
            c = ' ';
        }
    }
    if (!key.isNull()) {
        if (auto it = std::ranges::find_if(m_lines, [&key](const Line& l) { return l.key == key; }); it != m_lines.end()) {
            it->text = clean;
            update();
            return;
        }
    }
    m_lines.push_back({ clean, color, key });
    if (m_lines.size() > s_maxLines) {
        m_lines.pop_front();
    } else if (m_scroll > 0) {
        ++m_scroll;  // keep the same lines on screen while scrolled up
    }
    update();
}

void LogView::clear()
{
    m_lines.clear();
    m_scroll = 0;
    m_progress = -1;
    update();
}

void LogView::setProgress(float progress)
{
    m_progress = progress;
    update();
}

void LogView::watch(Task* task)
{
    // a task's own status is mostly "Executing task n out of m"; its steps say what is going on
    connect(task, &Task::stepProgress, this, [this](const TaskStepProgress& step) {
        QString line = step.status;
        if (!step.details.isEmpty() && step.details != step.status) {
            line += line.isEmpty() ? step.details : ": " + step.details;
        }
        if (!line.isEmpty()) {
            add(step.state == TaskStepState::Failed ? QObject::tr("Failed: %1").arg(line) : line, {}, step.uid);
        }
    });
    connect(task, &Task::details, this, [this](const QString& text) { add(text); });
    connect(task, &Task::warningLogged, this, [this](const QString& text) { add(text, Tui::TerminalColor::yellow); });
    connect(task, &Task::progress, this,
            [this](qint64 current, qint64 total) { setProgress(total > 0 ? static_cast<float>(current) / static_cast<float>(total) : -1); });
}

void LogView::runInDialog(Tui::ZWidget* parent, const QString& title, Task* task, std::function<void(bool ok)> finished)
{
    auto* dialog = new Tui::ZDialog(parent);
    dialog->setOptions(Tui::ZWindow::CloseOption | Tui::ZWindow::DeleteOnClose);
    dialog->setWindowTitle(title);
    dialog->setGeometry(parent->geometry().adjusted(4, 2, -4, -2));
    auto* log = new LogView(dialog);
    auto* layout = new Tui::ZVBoxLayout();
    layout->addWidget(log);
    dialog->setLayout(layout);
    log->setFocus();
    log->watch(task);
    // the dialog may be closed early; the task still runs to the end
    QObject::connect(task, &Task::finished, parent, [task, finished = std::move(finished), dialog = QPointer(dialog), log] {
        const bool ok = task->wasSuccessful();
        if (dialog && ok) {
            dialog->close();
        } else if (dialog) {
            dialog->setWindowTitle(tr("Failed (Esc closes)"));
            log->add(task->failReason(), Tui::TerminalColor::red);
        }
        task->deleteLater();
        finished(ok);
    });
    task->start();
}

void LogView::paintEvent(Tui::ZPaintEvent* event)
{
    auto* painter = event->painter();
    // the terminal's own colours, like the game's output would look anywhere else
    const auto fg = Tui::ZColor::defaultColor();
    const auto bg = Tui::ZColor::defaultColor();
    painter->clear(fg, bg);
    int top = 0;
    if (m_progress >= 0) {
        const QString percent = QString(" %1%").arg(std::lround(m_progress * 100));
        const int width = std::max(0, geometry().width() - static_cast<int>(percent.size()));
        const int filled = static_cast<int>(std::lround(m_progress * width));
        painter->writeWithColors(0, 0, QString(filled, u'█') + QString(width - filled, u'░') + percent, fg, bg);
        top = 1;
    }
    const int rows = geometry().height() - top;
    const int end = static_cast<int>(m_lines.size()) - m_scroll;
    for (int row = 0, i = std::max(0, end - rows); i < end; ++i, ++row) {
        const auto& line = m_lines[i];
        painter->writeWithColors(0, top + row, line.text, line.color.colorType() == Tui::ZColor::Default ? fg : line.color, bg);
    }
}

void LogView::keyEvent(Tui::ZKeyEvent* event)
{
    const int page = std::max(1, geometry().height() - 1);
    const int max = std::max(0, static_cast<int>(m_lines.size()) - 1);
    switch (event->key()) {
        case Tui::Key_Up: m_scroll = std::min(max, m_scroll + 1); break;
        case Tui::Key_Down: m_scroll = std::max(0, m_scroll - 1); break;
        case Tui::Key_PageUp: m_scroll = std::min(max, m_scroll + page); break;
        case Tui::Key_PageDown: m_scroll = std::max(0, m_scroll - page); break;
        case Tui::Key_Home: m_scroll = max; break;
        case Tui::Key_End: m_scroll = 0; break;
        default: Tui::ZWidget::keyEvent(event); return;
    }
    update();
}
