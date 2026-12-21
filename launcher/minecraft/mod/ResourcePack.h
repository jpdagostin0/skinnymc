#pragma once

#include "minecraft/mod/DataPack.h"

#include <QMutex>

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
};
