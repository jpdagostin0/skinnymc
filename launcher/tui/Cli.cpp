// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Cli.h"

#include <QCoreApplication>

#include <iostream>

#include "Application.h"
#include "InstanceImportTask.h"
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/auth/AccountList.h"
#include "tui/HeadlessLaunch.h"

namespace {

void finish(int code)
{
    std::cout.flush();
    QCoreApplication::exit(code);
}

}  // namespace

void Cli::launch(const QString& instanceId, const QString& profile, const QString& offlineName, const QString& server, const QString& world)
{
    auto* instance = APPLICATION->instances()->getInstanceById(instanceId);
    if (!instance) {
        std::cerr << "No instance with ID " << instanceId.toStdString() << "\n";
        return finish(1);
    }

    auto* accounts = APPLICATION->accounts();
    MinecraftAccountPtr account = profile.isEmpty() ? accounts->defaultAccount() : accounts->getAccountByProfileName(profile);
    if (!account && !offlineName.isEmpty()) {
        account = MinecraftAccount::createOffline(offlineName);
    }
    if (!account) {
        std::cerr << (profile.isEmpty() ? std::string("No default account; pass --offline <name> or add one in the interface.")
                                        : "No account named " + profile.toStdString())
                  << "\n";
        return finish(1);
    }

    MinecraftTarget::Ptr target;
    if (!server.isEmpty()) {
        target = std::make_shared<MinecraftTarget>(MinecraftTarget::parse(server, false));
    } else if (!world.isEmpty()) {
        target = std::make_shared<MinecraftTarget>(MinecraftTarget::parse(world, true));
    }

    auto* launch = new HeadlessLaunch(instance, account, target, this);
    launch->setOfflineName(offlineName);
    connect(launch, &HeadlessLaunch::logLine, this, [](const QString& line, MessageLevel) {
        std::cout << line.toStdString();
        if (!line.endsWith('\n')) {
            std::cout << '\n';
        }
        std::cout.flush();
    });
    connect(launch, &HeadlessLaunch::status, this, [](const QString& text) { std::cerr << text.toStdString() << "\n"; });
    connect(launch, &HeadlessLaunch::finished, this, [](bool ok, const QString& reason) {
        if (!ok) {
            std::cerr << reason.toStdString() << "\n";
        }
        finish(ok ? 0 : 1);
    });
    QString error;
    if (!launch->start(&error)) {
        std::cerr << error.toStdString() << "\n";
        finish(1);
    }
}

void Cli::import(const QList<QUrl>& urls)
{
    m_imports = urls;
    importNext();
}

void Cli::importNext()
{
    if (m_imports.isEmpty()) {
        return finish(m_failed ? 1 : 0);
    }
    const QUrl url = m_imports.takeFirst();
    std::cerr << "Importing " << url.toString().toStdString() << "\n";

    auto* task = APPLICATION->instances()->wrapInstanceTask(new InstanceImportTask(url, true));
    connect(task, &Task::status, this, [](const QString& text) { std::cerr << "  " << text.toStdString() << "\n"; });
    connect(task, &Task::failed, this, [this](const QString& reason) {
        std::cerr << "Import failed: " << reason.toStdString() << "\n";
        m_failed = true;
    });
    connect(task, &Task::succeeded, this, [] { std::cerr << "Imported.\n"; });
    connect(task, &Task::finished, this, [this, task] {
        task->deleteLater();
        importNext();
    });
    task->start();
}
