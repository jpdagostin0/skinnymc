// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>
#include <memory>

#include <Tui/ZRoot.h>
#include <Tui/ZTerminal.h>

/// Terminal front end: lists instances, creates and launches them and shows their logs.
class TerminalUi : public QObject {
    Q_OBJECT
   public:
    explicit TerminalUi(QObject* parent = nullptr);
    ~TerminalUi() override;

    void start();

   private:
    std::unique_ptr<Tui::ZTerminal> m_terminal;
    std::unique_ptr<Tui::ZRoot> m_root;
};
