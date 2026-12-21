// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <vector>

#include "content/import/Plan.h"
#include "core/Result.h"
#include "core/Zip.h"

namespace content::imports {

struct Detected {
    PackType type = PackType::Modrinth;
    std::string root;  ///< Prism/MultiMC: folder of instance.cfg inside the archive, "" or "Name/"
};

/// Prism's detection: the first entry, in archive order, that is a top-level modrinth.index.json, a top-level
/// manifest.json, or an instance.cfg at any depth decides the type.
core::Result<Detected> detect(const std::vector<core::zip::Entry>& entries);

}  // namespace content::imports
