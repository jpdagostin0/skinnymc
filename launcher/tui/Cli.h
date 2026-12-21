// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QList>
#include <QObject>
#include <QUrl>

/// Non-interactive commands (`--launch`, `--import`): progress and logs go to the terminal, then the app exits.
class Cli : public QObject {
    Q_OBJECT
   public:
    explicit Cli(QObject* parent = nullptr) : QObject(parent) {}

    void launch(const QString& instanceId, const QString& profile, const QString& offlineName, const QString& server, const QString& world);
    void import(const QList<QUrl>& urls);

   private:
    void importNext();

    QList<QUrl> m_imports;
    bool m_failed = false;
};
