// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>
#include <QString>

#include <functional>
#include <vector>

#include "meta/Version.h"
#include "meta/VersionList.h"
#include "minecraft/ModLoaderType.h"

/// Minecraft and mod loader versions from the metadata server.
namespace MetaVersions {

/// Calls \a done once \a list is loaded (right away if it already is), with an error message if loading failed.
void load(const Meta::VersionList::Ptr& list, QObject* context, std::function<void(const QString& error)> done);

/// The loader version to use for \a minecraft: the recommended one, else the newest compatible one.
Meta::Version::Ptr pickLoaderVersion(const Meta::VersionList::Ptr& list, const QString& minecraft);

/// The mod loaders that can be installed on \a minecraft. Needs the metadata index to be loaded.
std::vector<ModLoaderType> loadersFor(const QString& minecraft);

}  // namespace MetaVersions
