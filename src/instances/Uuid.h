// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>

namespace instances {

/// A random (version 4) UUID as 32 lowercase hex digits without dashes, as Prism stores instance uuids and
/// account client tokens (QUuid::Id128).
std::string randomUuid();

}  // namespace instances
