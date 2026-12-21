// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <toml++/toml.hpp>

namespace content::toml_util {

/// Parses TOML text; std::nullopt when it isn't valid (never throws, whatever TOML_EXCEPTIONS is).
inline std::optional<toml::table> parse(std::string_view text)
{
#if TOML_EXCEPTIONS
    try {
        return toml::parse(text);
    } catch (const std::exception&) {
        // std::exception rather than toml::parse_error: the latter isn't always caught with libc++
        return std::nullopt;
    }
#else
    auto result = toml::parse(text);
    if (!result) {
        return std::nullopt;
    }
    return std::move(result).table();
#endif
}

/// A string member, else \a fallback.
inline std::string string(const toml::table& table, std::string_view key, std::string fallback = {})
{
    if (const auto* node = table.get_as<std::string>(key)) {
        return node->get();
    }
    return fallback;
}

}  // namespace content::toml_util
