// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>

#include "MessageLevel.h"
#include "minecraft/auth/MinecraftAccount.h"
#include "minecraft/launch/MinecraftTarget.h"

class LaunchTask;
class MinecraftInstance;

/// Launches an instance without any dialogs or windows and reports progress through signals.
class HeadlessLaunch : public QObject {
    Q_OBJECT
   public:
    HeadlessLaunch(MinecraftInstance* instance, MinecraftAccountPtr account, MinecraftTarget::Ptr target = nullptr, QObject* parent = nullptr);

    /// Starts the launch. Returns false and sets \a error if it could not be started.
    bool start(QString* error);
    void kill();
    /// play as \a name instead of the account's profile name
    void setOfflineName(const QString& name) { m_offlineName = name; }
    bool isRunning() const { return m_task != nullptr; }
    MinecraftInstance* instance() const { return m_instance; }

   signals:
    void logLine(const QString& line, MessageLevel level);
    void status(const QString& text);
    void progress(qint64 current, qint64 total);
    void finished(bool ok, const QString& reason);

   private:
    void done(bool ok, const QString& reason);

    MinecraftInstance* m_instance;
    MinecraftAccountPtr m_account;
    MinecraftTarget::Ptr m_target;
    QString m_offlineName;
    LaunchTask* m_task = nullptr;
};
