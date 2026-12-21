// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "core/Json.h"

namespace content::packmeta {

struct PackInfo {
    int packFormat = 0;
    std::string description;  ///< plain text
};

/// pack.mcmeta of a resource or data pack; std::nullopt when it isn't valid (no "pack" object). Trailing
/// garbage after the JSON is ignored, as Minecraft does.
std::optional<PackInfo> parse(std::string_view mcmeta);

/// A text component (https://minecraft.wiki/w/Raw_JSON_text_format) as plain text: strings, arrays, and
/// objects with "text" and "extra"; formatting is dropped because the terminal shows plain text.
std::string componentText(const core::Json& component);

}  // namespace content::packmeta
