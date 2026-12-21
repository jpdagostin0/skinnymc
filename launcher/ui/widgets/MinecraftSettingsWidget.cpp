// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2022 Jamie Mansfield <jmansfield@cadixdev.org>
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (C) 2024 TheKodeToad <TheKodeToad@proton.me>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "MinecraftSettingsWidget.h"
#include "modplatform/ModIndex.h"
#include "ui_MinecraftSettingsWidget.h"

#include <QFileDialog>
#include "Application.h"
#include "BuildConfig.h"
#include "Json.h"
#include "minecraft/ModLoaderType.h"
#include "minecraft/PackProfile.h"
#include "minecraft/WorldList.h"
#include "minecraft/auth/AccountList.h"
#include "settings/Setting.h"
#include "ui/Icons.h"

MinecraftSettingsWidget::MinecraftSettingsWidget(MinecraftInstance* instance, QWidget* parent)
    : QWidget(parent), m_instance(instance), m_ui(new Ui::MinecraftSettingsWidget)
{
    m_ui->setupUi(this);

    if (m_instance == nullptr) {
        m_ui->settingsTabs->removeTab(1);

        m_ui->openGlobalSettingsButton->setVisible(false);
        m_ui->instanceAccountGroupBox->hide();
        m_ui->serverJoinGroupBox->hide();
        m_ui->globalDataPacksGroupBox->hide();
        m_ui->loaderGroup->hide();
        m_ui->latestMCVersionGroupBox->hide();
    } else {
        m_javaSettings = new JavaSettingsWidget(m_instance, this);
        m_ui->javaScrollArea->setWidget(m_javaSettings);

        m_ui->maximizedWarning->setText(
            tr("<span style=\" font-weight:600; color:#f5c211;\">Warning</span><span style=\" color:#f5c211;\">: The maximized option is "
               "not fully supported on this Minecraft version.</span>"));

        m_ui->consoleSettingsBox->setCheckable(true);
        m_ui->windowSizeGroupBox->setCheckable(true);

        m_quickPlaySingleplayer = m_instance->traits().contains("feature:is_quick_play_singleplayer");
        if (m_quickPlaySingleplayer) {
            auto* worlds = m_instance->worldList();
            worlds->update();
            for (const auto& world : worlds->allWorlds()) {
                m_ui->worldsCb->addItem(world.folderName());
            }
        } else {
            m_ui->worldsCb->hide();
            m_ui->worldJoinButton->hide();
            m_ui->serverJoinAddressButton->setChecked(true);
            m_ui->serverJoinAddress->setEnabled(true);
            m_ui->serverJoinAddressButton->setStyleSheet("QRadioButton::indicator { width: 0px; height: 0px; }");
        }

        connect(m_ui->openGlobalSettingsButton, &QCommandLinkButton::clicked, this, &MinecraftSettingsWidget::openGlobalSettings);
        connect(m_ui->serverJoinAddressButton, &QAbstractButton::toggled, m_ui->serverJoinAddress, &QWidget::setEnabled);
        connect(m_ui->worldJoinButton, &QAbstractButton::toggled, m_ui->worldsCb, &QWidget::setEnabled);

        connect(m_ui->globalDataPacksGroupBox, &QGroupBox::toggled, this, [this](bool value) {
            m_instance->settings()->set("GlobalDataPacksEnabled", value);
            if (!value) {
                m_instance->settings()->reset("GlobalDataPacksPath");
            }
        });
        connect(m_ui->dataPacksPathEdit, &QLineEdit::editingFinished, this, &MinecraftSettingsWidget::saveDataPacksPath);
        connect(m_ui->dataPacksPathBrowse, &QPushButton::clicked, this, &MinecraftSettingsWidget::selectDataPacksFolder);

        auto* loaderGrid = qobject_cast<QGridLayout*>(m_ui->loaderGroup->layout());
        Q_ASSERT(loaderGrid != nullptr);

        int loaderRow = 0;
        int loaderCol = 0;

        for (const auto loader : ModLoaderType::all()) {
            if (loader == ModLoaderType::DataPack) {
                continue;
            }

            auto* checkBox = new QCheckBox(loader.displayName(), m_ui->loaderGroup);
            if (const auto icon = loader.icon(); icon.has_value()) {
                checkBox->setIcon(Icons::get(icon.value()));
            }

            loaderGrid->addWidget(checkBox, loaderRow, loaderCol);
            m_loaderCheckBoxes.append({ loader, checkBox });

            ++loaderCol;
            if (loaderCol > 1) {
                loaderCol = 0;
                ++loaderRow;
            }
        }

        loaderGrid->setColumnStretch(2, 1);

        auto latestVersion = m_instance->settings()->getSetting("UseLatestMinecraftVersion");
        connect(latestVersion.get(), &Setting::SettingChanged, this, [this](const Setting&, const QVariant&) {
            m_ui->latestMCVersionGroupBox->setChecked(m_instance->settings()->get("UseLatestMinecraftVersion").toBool());
        });
    }

    m_ui->maximizedWarning->hide();

    connect(m_ui->maximizedCheckBox, &QCheckBox::toggled, this,
            [this](const bool value) { m_ui->maximizedWarning->setVisible(value && (m_instance == nullptr || !m_instance->isLegacy())); });

    loadSettings();
}

MinecraftSettingsWidget::~MinecraftSettingsWidget()
{
    delete m_ui;
}

void MinecraftSettingsWidget::loadSettings()
{
    SettingsObject* settings = nullptr;

    if (m_instance != nullptr) {
        settings = m_instance->settings();
    } else {
        settings = APPLICATION->settings();
    }

    // Game Window
    m_ui->windowSizeGroupBox->setChecked(m_instance == nullptr || settings->get("OverrideWindow").toBool() ||
                                         settings->get("OverrideMiscellaneous").toBool());
    m_ui->maximizedCheckBox->setChecked(settings->get("LaunchMaximized").toBool());
    m_ui->windowWidthSpinBox->setValue(settings->get("MinecraftWinWidth").toInt());
    m_ui->windowHeightSpinBox->setValue(settings->get("MinecraftWinHeight").toInt());
    m_ui->closeAfterLaunchCheck->setChecked(settings->get("CloseAfterLaunch").toBool());
    m_ui->quitAfterGameStopCheck->setChecked(settings->get("QuitAfterGameStop").toBool());

    // Console
    m_ui->consoleSettingsBox->setChecked(m_instance == nullptr || settings->get("OverrideConsole").toBool());
    m_ui->showConsoleCheck->setChecked(settings->get("ShowConsole").toBool());
    m_ui->autoCloseConsoleCheck->setChecked(settings->get("AutoCloseConsole").toBool());
    m_ui->showConsoleErrorCheck->setChecked(settings->get("ShowConsoleOnError").toBool());

    if (m_javaSettings != nullptr) {
        m_javaSettings->loadSettings();
    }

    if (m_instance != nullptr) {
        // HACK: if we change enable state of child widgets while it's unchecked this creates inconsistency
        m_ui->serverJoinGroupBox->setChecked(true);

        if (auto server = settings->get("JoinServerOnLaunchAddress").toString(); !server.isEmpty()) {
            m_ui->serverJoinAddress->setText(server);
            m_ui->serverJoinAddressButton->setChecked(true);
            m_ui->worldJoinButton->setChecked(false);
            m_ui->serverJoinAddress->setEnabled(true);
            m_ui->worldsCb->setEnabled(false);
        } else if (auto world = settings->get("JoinWorldOnLaunch").toString(); !world.isEmpty() && m_quickPlaySingleplayer) {
            m_ui->worldsCb->setCurrentText(world);
            m_ui->serverJoinAddressButton->setChecked(false);
            m_ui->worldJoinButton->setChecked(true);
            m_ui->serverJoinAddress->setEnabled(false);
            m_ui->worldsCb->setEnabled(true);
        } else {
            m_ui->serverJoinAddressButton->setChecked(true);
            m_ui->worldJoinButton->setChecked(false);
            m_ui->serverJoinAddress->setEnabled(true);
            m_ui->worldsCb->setEnabled(false);
        }

        m_ui->serverJoinGroupBox->setChecked(settings->get("JoinServerOnLaunch").toBool());

        m_ui->instanceAccountGroupBox->setChecked(settings->get("UseAccountForInstance").toBool());
        updateAccountsMenu(*settings);

        const auto loaders = m_instance->getPackProfile()->getSupportedModLoadersOrOverride();

        m_ui->loaderGroup->blockSignals(true);
        m_ui->loaderGroup->setChecked(settings->get("OverrideModDownloadLoaders").toBool());
        m_ui->loaderGroup->blockSignals(false);

        for (const auto& [loader, checkBox] : m_loaderCheckBoxes) {
            checkBox->blockSignals(true);
            checkBox->setChecked(loaders.contains(loader));
            checkBox->blockSignals(false);
        }

        m_ui->latestMCVersionGroupBox->setChecked(settings->get("UseLatestMinecraftVersion").toBool());
        auto autoUpdateType = settings->get("UseLatestMinecraftVersionType").toString() == "release";
        m_ui->releaseRadioButton->setChecked(autoUpdateType);
        m_ui->anyRadioButton->setChecked(!autoUpdateType);
    }

    m_ui->globalDataPacksGroupBox->blockSignals(true);
    m_ui->dataPacksPathEdit->blockSignals(true);
    m_ui->globalDataPacksGroupBox->setChecked(settings->get("GlobalDataPacksEnabled").toBool());
    m_ui->dataPacksPathEdit->setText(settings->get("GlobalDataPacksPath").toString().trimmed());
    m_ui->globalDataPacksGroupBox->blockSignals(false);
    m_ui->dataPacksPathEdit->blockSignals(false);
}

void MinecraftSettingsWidget::saveSettings()
{
    SettingsObject* settings = nullptr;

    if (m_instance != nullptr) {
        settings = m_instance->settings();
    } else {
        settings = APPLICATION->settings();
    }

    // Console
    bool console = m_instance == nullptr || m_ui->consoleSettingsBox->isChecked();

    if (m_instance != nullptr) {
        settings->set("OverrideConsole", console);
    }

    if (console) {
        settings->set("ShowConsole", m_ui->showConsoleCheck->isChecked());
        settings->set("AutoCloseConsole", m_ui->autoCloseConsoleCheck->isChecked());
        settings->set("ShowConsoleOnError", m_ui->showConsoleErrorCheck->isChecked());
    } else {
        settings->reset("ShowConsole");
        settings->reset("AutoCloseConsole");
        settings->reset("ShowConsoleOnError");
    }

    // Game Window
    bool window = m_instance == nullptr || m_ui->windowSizeGroupBox->isChecked();

    if (m_instance != nullptr) {
        settings->set("OverrideWindow", window);
        settings->set("OverrideMiscellaneous", window);
    }

    if (window) {
        settings->set("LaunchMaximized", m_ui->maximizedCheckBox->isChecked());
        settings->set("MinecraftWinWidth", m_ui->windowWidthSpinBox->value());
        settings->set("MinecraftWinHeight", m_ui->windowHeightSpinBox->value());
        settings->set("CloseAfterLaunch", m_ui->closeAfterLaunchCheck->isChecked());
        settings->set("QuitAfterGameStop", m_ui->quitAfterGameStopCheck->isChecked());
    } else {
        settings->reset("LaunchMaximized");
        settings->reset("MinecraftWinWidth");
        settings->reset("MinecraftWinHeight");
        settings->reset("CloseAfterLaunch");
        settings->reset("QuitAfterGameStop");
    }

    if (m_instance != nullptr) {
        const bool overrideLoaders = m_ui->loaderGroup->isChecked();
        settings->set("OverrideModDownloadLoaders", overrideLoaders);
        if (overrideLoaders) {
            saveSelectedLoaders();
        } else {
            settings->reset("ModDownloadLoaders");
        }
    }

    if (m_instance != nullptr) {
        // Join server on launch
        bool joinServerOnLaunch = m_ui->serverJoinGroupBox->isChecked();
        settings->set("JoinServerOnLaunch", joinServerOnLaunch);
        if (joinServerOnLaunch) {
            if (m_ui->serverJoinAddressButton->isChecked() || !m_quickPlaySingleplayer) {
                settings->set("JoinServerOnLaunchAddress", m_ui->serverJoinAddress->text());
                settings->reset("JoinWorldOnLaunch");
            } else {
                settings->set("JoinWorldOnLaunch", m_ui->worldsCb->currentText());
                settings->reset("JoinServerOnLaunchAddress");
            }
        } else {
            settings->reset("JoinServerOnLaunchAddress");
            settings->reset("JoinWorldOnLaunch");
        }

        // Use an account for this instance
        bool useAccountForInstance = m_ui->instanceAccountGroupBox->isChecked();
        settings->set("UseAccountForInstance", useAccountForInstance);
        if (useAccountForInstance) {
            int accountIndex = m_ui->instanceAccountSelector->currentIndex();

            if (accountIndex != -1) {
                const MinecraftAccountPtr account = APPLICATION->accounts()->at(accountIndex);
                if (account != nullptr) {
                    settings->set("InstanceAccountId", account->profileId());
                }
            }
        } else {
            settings->reset("InstanceAccountId");
        }

        settings->set("UseLatestMinecraftVersion", m_ui->latestMCVersionGroupBox->isChecked());
        settings->set("UseLatestMinecraftVersionType", m_ui->releaseRadioButton->isChecked() ? "release" : "any");
    }

    if (m_javaSettings != nullptr) {
        m_javaSettings->saveSettings();
    }
}

void MinecraftSettingsWidget::openGlobalSettings()
{
    const QString id = m_ui->settingsTabs->currentWidget()->objectName();

    qDebug() << id;

    if (id == "javaPage") {
        APPLICATION->ShowGlobalSettings(this, "java-settings");
    } else {  // TODO select tab
        APPLICATION->ShowGlobalSettings(this, "minecraft-settings");
    }
}

void MinecraftSettingsWidget::updateAccountsMenu(SettingsObject& settings) const
{
    m_ui->instanceAccountSelector->clear();
    auto* accounts = APPLICATION->accounts();
    int accountIndex = accounts->findAccountByProfileId(settings.get("InstanceAccountId").toString());

    for (int i = 0; i < accounts->count(); i++) {
        MinecraftAccountPtr account = accounts->at(i);

        QIcon face = account->getFace();

        if (face.isNull()) {
            face = Icons::get("noaccount");
        }

        m_ui->instanceAccountSelector->addItem(face, account->profileName(), i);
        if (i == accountIndex) {
            m_ui->instanceAccountSelector->setCurrentIndex(i);
        }
    }
}

void MinecraftSettingsWidget::saveSelectedLoaders()
{
    QStringList loaders;

    for (const auto& [loader, checkBox] : m_loaderCheckBoxes) {
        if (checkBox->isChecked()) {
            loaders.append(loader.toString());
        }
    }

    m_instance->settings()->set("ModDownloadLoaders", Json::fromStringList(loaders));
}

void MinecraftSettingsWidget::saveDataPacksPath()
{
    if (QDir::separator() != '/') {
        m_ui->dataPacksPathEdit->setText(m_ui->dataPacksPathEdit->text().replace(QDir::separator(), '/'));
    }

    m_instance->settings()->set("GlobalDataPacksPath", m_ui->dataPacksPathEdit->text());
}

void MinecraftSettingsWidget::selectDataPacksFolder()
{
    QString path = QFileDialog::getExistingDirectory(this, tr("Select Global Data Packs Folder"), m_instance->gameRoot());

    if (path.isEmpty()) {
        return;
    }

    // if it's inside the instance dir, set path relative to .minecraft
    // (so that if it's directly in instance dir it will still lead with .. but more than two levels up are kept absolute)

    const QUrl instanceRootUrl = QUrl::fromLocalFile(m_instance->instanceRoot());
    const QUrl pathUrl = QUrl::fromLocalFile(path);

    if (instanceRootUrl.isParentOf(pathUrl)) {
        path = QDir(m_instance->gameRoot()).relativeFilePath(path);
    }

    m_ui->dataPacksPathEdit->setText(path);
    m_instance->settings()->set("GlobalDataPacksPath", path);
}
