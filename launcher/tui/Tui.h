// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>
#include <memory>

/// Terminal front end (`--tui`): lists instances, launches them and shows their logs.
class Tui : public QObject {
    Q_OBJECT
   public:
    explicit Tui(QObject* parent = nullptr);
    ~Tui() override;

    void start();

   private:
    struct State;
    std::unique_ptr<State> m_state;
};
