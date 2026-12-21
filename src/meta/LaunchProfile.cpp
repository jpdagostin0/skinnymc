// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the meta workstream
#include "meta/LaunchProfile.h"

namespace meta {

std::vector<std::filesystem::path> LaunchProfile::classpath() const { return {}; }
core::Status downloadGameFiles(const LaunchProfile&, core::Job&) { return core::fail("Not implemented yet."); }
core::Result<std::filesystem::path> prepareAssets(const LaunchProfile&, const std::filesystem::path&, core::Job&) { return core::fail("Not implemented yet."); }

}  // namespace meta
