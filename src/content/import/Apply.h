// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "content/import/Plan.h"
#include "core/Job.h"
#include "core/Result.h"
#include "instances/Instance.h"

namespace content::imports {

/// Makes the instance a resolved plan describes (CurseForge files resolved, blocked ones located): a new
/// instance named \a name (else the pack's name), the Prism instance or the overrides from \a archive, the
/// components (resolved), the ManagedPack* settings and the downloaded files. On failure the instance is removed.
core::Result<std::shared_ptr<instances::Instance>> apply(const Plan& plan, const std::filesystem::path& archive, const std::string& name,
                                                         core::Job& job);

}  // namespace content::imports
