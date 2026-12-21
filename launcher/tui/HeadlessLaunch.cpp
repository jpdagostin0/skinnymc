// SPDX-License-Identifier: GPL-3.0-only
#include "tui/HeadlessLaunch.h"

#include "BuildConfig.h"
#include "launch/LaunchTask.h"
#include "launch/LogModel.h"
#include "launch/steps/TextPrint.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/auth/AuthSession.h"

HeadlessLaunch::HeadlessLaunch(MinecraftInstance* instance, MinecraftAccountPtr account, MinecraftTarget::Ptr target, QObject* parent)
    : QObject(parent), m_instance(instance), m_account(std::move(account)), m_target(std::move(target))
{}

bool HeadlessLaunch::start(QString* error)
{
    if (!m_instance->canLaunch()) {
        *error = tr("%1 is already running.").arg(m_instance->name());
        return false;
    }
    if (!m_instance->reloadSettings()) {
        *error = tr("Couldn't load the instance profile.");
        return false;
    }

    auto session = std::make_shared<AuthSession>();
    session->launchMode = LaunchMode::Normal;
    m_account->fillSession(session);
    if (!m_offlineName.isEmpty()) {
        session->MakeOffline(m_offlineName);
        session->uuid = MinecraftAccount::uuidFromUsername(m_offlineName).toString(QUuid::Id128);
    }

    m_task = m_instance->createLaunchTask(session, m_target);
    if (!m_task) {
        *error = tr("Couldn't instantiate a launcher.");
        return false;
    }

    auto logModel = m_task->getLogModel();
    connect(logModel.get(), &QAbstractItemModel::rowsInserted, this, [this, model = logModel.get()](const QModelIndex&, int first, int last) {
        for (int row = first; row <= last; ++row) {
            const auto index = model->index(row, 0);
            const auto level = static_cast<MessageLevelValue>(index.data(LogModel::LevelRole).toInt());
            emit logLine(index.data().toString(), MessageLevel(level));
        }
    });

    connect(m_task, &LaunchTask::readyForLaunch, m_task, &LaunchTask::proceed);
    connect(m_task, &LaunchTask::requestProgress, this, [this](Task* task) {
        connect(task, &Task::status, this, &HeadlessLaunch::status);
        connect(task, &Task::progress, this, &HeadlessLaunch::progress);
        m_task->proceed();
    });
    connect(m_task, &Task::succeeded, this, [this] { done(true, {}); });
    connect(m_task, &Task::failed, this, [this](const QString& reason) { done(false, reason); });
    connect(m_task, &Task::aborted, this, [this] { done(false, tr("Killed.")); });

    const auto version = QString("%1 version: %2 (%3)\n")
                             .arg(BuildConfig.LAUNCHER_DISPLAYNAME, BuildConfig.printableVersionString(), BuildConfig.BUILD_PLATFORM);
    m_task->prependStep(makeShared<TextPrint>(m_task, version, MessageLevel::Launcher));
    m_task->start();
    return true;
}

void HeadlessLaunch::kill()
{
    if (m_task) {
        m_task->abort();
    }
}

void HeadlessLaunch::done(bool ok, const QString& reason)
{
    if (!m_task) {
        return;
    }
    m_task->disconnect(this);
    m_task = nullptr;
    emit finished(ok, reason);
}
