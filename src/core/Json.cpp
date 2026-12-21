// SPDX-License-Identifier: GPL-3.0-only
#include "core/Json.h"

#include "core/Fs.h"

namespace core {

Result<Json> parseJson(std::string_view text, const std::string& what)
{
    auto json = Json::parse(text, nullptr, false);
    if (json.is_discarded()) {
        return fail(what + " isn't valid JSON.");
    }
    return json;
}

Result<Json> readJson(const std::filesystem::path& file)
{
    auto text = fs::readText(file);
    if (!text) {
        return fail(text.error());
    }
    return parseJson(*text, file.string());
}

Status writeJson(const std::filesystem::path& file, const Json& json, int indent)
{
    return fs::writeAtomic(file, json.dump(indent, ' ', false, Json::error_handler_t::replace) + "\n");
}

}  // namespace core
