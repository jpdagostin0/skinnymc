#pragma once

#include <QString>

/// Facts about the environment the launcher runs in
namespace DesktopServices {
/**
 * Determine whether the launcher is running in a Flatpak environment
 */
bool isFlatpak();

/**
 * Determine whether the launcher is running in a Snap environment
 */
bool isSnap();

#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD) || defined(Q_OS_OPENBSD)
QString desktopEnvironment();
#endif
}  // namespace DesktopServices
