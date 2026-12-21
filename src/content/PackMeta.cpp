// SPDX-License-Identifier: GPL-3.0-only
#include "content/PackMeta.h"

#include <algorithm>
#include <format>

namespace content::packmeta {

namespace {

/// JSON up to the first byte that isn't part of it (Qt's parseUntilGarbage).
core::Json parseUntilGarbage(std::string_view text)
{
    try {
        return core::Json::parse(text);
    } catch (const core::Json::parse_error& error) {
        // error.byte lies somewhere inside the garbage token; the document ends at an earlier closing bracket
        auto end = std::min<std::size_t>(error.byte, text.size());
        while (end > 0) {
            end = text.find_last_of("}]", end - 1);
            if (end == std::string_view::npos) {
                break;
            }
            if (auto prefix = core::Json::parse(text.substr(0, end + 1), nullptr, false); !prefix.is_discarded()) {
                return prefix;
            }
        }
        return {};
    }
}

}  // namespace

std::optional<PackInfo> parse(std::string_view mcmeta)
{
    const auto document = parseUntilGarbage(mcmeta);
    const auto pack = core::value<core::Json>(document, "pack");
    if (!pack.is_object()) {
        return std::nullopt;
    }
    PackInfo info;
    info.packFormat = core::value<int>(pack, "pack_format", 0);
    if (const auto it = pack.find("description"); it != pack.end()) {
        info.description = componentText(*it);
    }
    return info;
}

std::string componentText(const core::Json& component)
{
    if (component.is_string()) {
        return component.get<std::string>();
    }
    if (component.is_boolean()) {
        return component.get<bool>() ? "true" : "false";
    }
    if (component.is_number_integer()) {
        return std::to_string(component.get<std::int64_t>());
    }
    if (component.is_number()) {
        return std::format("{}", component.get<double>());
    }
    std::string text;
    if (component.is_array()) {
        for (const auto& part : component) {
            text += componentText(part);
        }
    } else if (component.is_object()) {
        text = core::value<std::string>(component, "text");
        if (const auto extra = core::value<core::Json>(component, "extra"); extra.is_array()) {
            text += componentText(extra);
        }
    }
    return text;
}

}  // namespace content::packmeta
