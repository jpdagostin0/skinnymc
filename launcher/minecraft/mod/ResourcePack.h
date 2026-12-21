#pragma once

#include "minecraft/mod/DataPack.h"

#include <QImage>
#include <QMutex>
#include <QPixmap>
#include <QPixmapCache>
#include "ui/Icons.h"

class Version;

/* TODO:
 *
 * Store localized descriptions
 * */

class ResourcePack : public DataPack {
   public:
    ResourcePack(QFileInfo file_info) : DataPack(file_info) {}

    /** Gets, respectively, the lower and upper versions supported by the set pack format. */
    QMap<std::pair<int, int>, std::pair<Version, Version>> mappings() const override;

    QIcon fallbackIcon() const override { return Icons::get("resourcepacks"); }
};
