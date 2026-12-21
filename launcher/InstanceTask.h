#pragma once

#include <QDir>
#include <cstdint>
#include "settings/SettingsObject.h"
#include "tasks/Task.h"

class MinecraftInstance;

/// What to do when an imported modpack matches an existing managed instance
enum class ShouldUpdate : std::uint8_t { Update, SkipUpdating, Cancel };

class InstanceTask : public Task {
    Q_OBJECT
   public:
    InstanceTask() = default;
    ~InstanceTask() override = default;

    void setParentSettings(SettingsObject* settings) { m_globalSettings = settings; }

    void setStagingPath(const QString& stagingPath) { m_stagingPath = stagingPath; }

    void setCopyTemplateDir(const bool copyTemplateDir) { m_copyTemplateDir = copyTemplateDir; };

    void setTargetDir(const QString& dir) { m_targetDir = dir; }
    QString targetDir() const { return m_targetDir; }

    bool shouldConfirmUpdate() const { return m_confirmUpdate; }
    void setConfirmUpdate(bool confirm) { m_confirmUpdate = confirm; }

    /// whether to update a matching existing instance instead of creating a new one (default: new instance)
    void setShouldUpdate(ShouldUpdate shouldUpdate) { m_shouldUpdate = shouldUpdate; }
    ShouldUpdate shouldUpdate() const { return m_shouldUpdate; }

    bool shouldOverride() const { return m_overrideExisting; }
    bool shouldCopyTemplateDir() const { return m_copyTemplateDir; }

    QString originalInstanceID() const { return m_originalInstanceId; };

    QString modifiedName() const;
    QString originalName() const;
    QString name() const;
    QString version() const;

    void setName(const QString& name) { m_modifiedName = name; }
    void setOriginalName(const QString& name, const QString& version);

   protected:
    void setOverride(bool override, const QString& instanceIdToOverride = {});

    void scheduleToDelete(const QDir& dir, const QString& path, bool checkDisabled = false);
    void downloadFiles(MinecraftInstance* inst);

   public slots:
    bool abort() override;

   protected: /* data */
    SettingsObject* m_globalSettings{};
    QString m_targetDir;
    QString m_stagingPath;

    bool m_overrideExisting = false;
    bool m_confirmUpdate = true;
    bool m_copyTemplateDir = false;

    QString m_originalInstanceId;

    QString m_originalName;
    QString m_originalVersion;

    QString m_modifiedName;

    QStringList m_filesToRemove;
    ShouldUpdate m_shouldUpdate = ShouldUpdate::SkipUpdating;

    Task::Ptr m_gameFilesTask;
};
