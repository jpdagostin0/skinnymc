// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2026 Octol1ttle <l1ttleofficial@outlook.com>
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
 */

#include "EnsureAvailableMemory.h"

#include "HardwareInfo.h"

EnsureAvailableMemory::EnsureAvailableMemory(LaunchTask* parent, MinecraftInstance* instance) : LaunchStep(parent), m_instance(instance) {}

void EnsureAvailableMemory::executeTask()
{
#ifdef Q_OS_MACOS
    QString text;
    switch (MacOSHardwareInfo::memoryPressureLevel()) {
        case MacOSHardwareInfo::MemoryPressureLevel::Normal:
            emitSucceeded();
            return;
        case MacOSHardwareInfo::MemoryPressureLevel::Warning:
            text =
                tr("The system is under increased memory pressure.\n"
                   "This may lead to lag or slowdowns.\n"
                   "If possible, close other applications before continuing.");
            break;
        case MacOSHardwareInfo::MemoryPressureLevel::Critical:
            text =
                tr("Your system is under critical memory pressure.\n"
                   "This may lead to severe slowdowns, crashes or system instability.\n"
                   "It is recommended to close other applications or restart your system.");
            break;
    }

    if (m_instance->settings()->get("LowMemWarning").toBool()) {
        emit logLine(text, MessageLevel::Warning);
    }
    emitSucceeded();
#else
    const uint64_t available = HardwareInfo::availableRamMiB();
    if (available == 0) {
        // could not read
        emitSucceeded();
        return;
    }

    const uint64_t settingMin = m_instance->settings()->get("MinMemAlloc").toUInt();
    const uint64_t settingMax = m_instance->settings()->get("MaxMemAlloc").toUInt();
    const uint64_t max = std::max(settingMin, settingMax);

    if (static_cast<double>(max) * 0.7 > static_cast<double>(available)) {
        if (m_instance->settings()->get("LowMemWarning").toBool()) {
            emit logLine(tr("There might not be enough free RAM to launch this instance with the current memory settings "
                            "(maximum allocated: %1 MiB, free: %2 MiB out of %3 MiB total).")
                             .arg(max)
                             .arg(available)
                             .arg(HardwareInfo::totalRamMiB()),
                         MessageLevel::Warning);
        }
    }

    emitSucceeded();
#endif
}
