// SPDX-License-Identifier: GPL-3.0-only
#include "meta/GradleSpecifier.h"

#include <algorithm>
#include <regex>

namespace meta {

GradleSpecifier GradleSpecifier::parse(const std::string& text)
{
    static const std::regex s_matcher(R"(([^:@]+):([^:@]+):([^:@]+)(?::([^:@]+))?(?:@([^:@]+))?)");
    GradleSpecifier out;
    out.raw = text;
    std::smatch match;
    if (!std::regex_match(text, match, s_matcher)) {
        return out;
    }
    out.valid = true;
    out.group = match[1].str();
    out.artifact = match[2].str();
    out.version = match[3].str();
    out.classifier = match[4].str();
    if (match[5].matched) {
        out.extension = match[5].str();
    }
    return out;
}

std::string GradleSpecifier::serialize() const
{
    if (!valid) {
        return raw;
    }
    std::string out = group + ":" + artifact + ":" + version;
    if (!classifier.empty()) {
        out += ":" + classifier;
    }
    if (extension) {
        out += "@" + *extension;
    }
    return out;
}

std::string GradleSpecifier::fileName() const
{
    if (!valid) {
        return {};
    }
    std::string out = artifact + "-" + version;
    if (!classifier.empty()) {
        out += "-" + classifier;
    }
    return out + "." + extension.value_or("jar");
}

std::string GradleSpecifier::toPath(const std::string& fileNameOverride) const
{
    if (!valid) {
        return {};
    }
    std::string path = group;
    std::ranges::replace(path, '.', '/');
    return path + "/" + artifact + "/" + version + "/" + (fileNameOverride.empty() ? fileName() : fileNameOverride);
}

}  // namespace meta
