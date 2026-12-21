// SPDX-License-Identifier: GPL-3.0-only
// STUB: replaced by the content workstream
#include "content/Import.h"

namespace content {

core::Result<std::shared_ptr<instances::Instance>> importInstance(const std::string&, core::Job&, const std::string&) { return core::fail("Not implemented yet."); }
core::Result<std::shared_ptr<instances::Instance>> installModpack(const Project&, const FileVersion&, core::Job&) { return core::fail("Not implemented yet."); }

}  // namespace content
