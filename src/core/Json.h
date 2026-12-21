// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>

#include <nlohmann/json.hpp>

#include "core/Result.h"

namespace core {

using Json = nlohmann::json;

Result<Json> parseJson(std::string_view text, const std::string& what);  ///< \a what names it in errors
Result<Json> readJson(const std::filesystem::path& file);
Status writeJson(const std::filesystem::path& file, const Json& json, int indent = 4);  ///< atomic

/// The member as T, or \a fallback if missing or of another type (never throws).
template <typename T>
T value(const Json& object, const char* key, T fallback = {})
{
    if (!object.is_object()) {
        return fallback;
    }
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) {
        return fallback;
    }
    try {
        return it->get<T>();
    } catch (const nlohmann::json::exception&) {
        return fallback;
    }
}

}  // namespace core
