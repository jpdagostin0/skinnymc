// SPDX-License-Identifier: GPL-3.0-only
#include "meta/MetaJson.h"

#include <algorithm>

namespace meta {

std::vector<Require> parseRequires(const core::Json& object, const char* key)
{
    std::vector<Require> out;
    if (!object.is_object()) {
        return out;
    }
    const auto list = object.find(key);
    if (list == object.end() || !list->is_array()) {
        return out;
    }
    for (const auto& entry : *list) {
        Require require{ core::value<std::string>(entry, "uid"), core::value<std::string>(entry, "equals"),
                         core::value<std::string>(entry, "suggests") };
        if (require.uid.empty()) {
            continue;
        }
        // a std::set keyed by uid in Prism: the first entry for a uid wins
        const auto at = std::ranges::lower_bound(out, require.uid, {}, &Require::uid);
        if (at == out.end() || at->uid != require.uid) {
            out.insert(at, std::move(require));
        }
    }
    return out;
}

core::Json serializeRequires(const std::vector<Require>& requires_)
{
    auto out = core::Json::array();
    for (const auto& require : requires_) {
        core::Json entry = { { "uid", require.uid } };
        if (!require.equals.empty()) {
            entry["equals"] = require.equals;
        }
        if (!require.suggests.empty()) {
            entry["suggests"] = require.suggests;
        }
        out.push_back(std::move(entry));
    }
    return out;
}

}  // namespace meta
