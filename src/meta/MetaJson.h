// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <vector>

#include "core/Json.h"
#include "meta/Meta.h"

namespace meta {

/// "requires"/"conflicts" arrays of Prism meta ({uid, equals, suggests}), sorted by uid and unique like
/// Prism's RequireSet.
std::vector<Require> parseRequires(const core::Json& object, const char* key);
/// The reverse, for mmc-pack.json's cachedRequires / cachedConflicts.
core::Json serializeRequires(const std::vector<Require>& requires_);

}  // namespace meta
