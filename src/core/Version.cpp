// SPDX-License-Identifier: GPL-3.0-only
#include "core/Version.h"

#include <algorithm>
#include <cctype>

namespace core {

namespace {
bool isDigit(char c)
{
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}
}  // namespace

std::strong_ordering Version::Section::operator<=>(const Section& other) const
{
    if (type == Type::Numeric && other.type == Type::Numeric) {
        if (value.size() != other.value.size()) {
            return value.size() <=> other.value.size();
        }
        return value.compare(other.value) <=> 0;
    }
    if (type == Type::Null) {
        return other.type == Type::PreRelease ? std::strong_ordering::greater : std::strong_ordering::less;
    }
    if (other.type == Type::Null) {
        return type == Type::PreRelease ? std::strong_ordering::less : std::strong_ordering::greater;
    }
    const auto minLen = std::min(value.size(), other.value.size());
    for (std::size_t i = 0; i < minLen; ++i) {
        if (value[i] != other.value[i]) {
            return static_cast<unsigned char>(value[i]) <=> static_cast<unsigned char>(other.value[i]);
        }
    }
    return value.size() <=> other.value.size();
}

Version::Version(std::string text) : m_text(std::move(text))
{
    const auto len = m_text.size();
    for (std::size_t i = 0; i < len;) {
        Section cur{ Section::Type::Textual, {} };
        const char c = m_text[i];
        if (c == '+') {
            break;  // appendices don't count
        }
        if (c == '-' || c == ' ') {
            cur.value += c;
            ++i;
            if (i < len && !isDigit(m_text[i])) {
                cur.type = Section::Type::PreRelease;
            }
        } else if (isDigit(c)) {
            cur.type = Section::Type::Numeric;
        }
        for (; i < len; ++i) {
            const char r = m_text[i];
            if ((isDigit(r) != (cur.type == Section::Type::Numeric)) || (r == ' ' && cur.type == Section::Type::Numeric) ||
                (r == '-' && cur.type != Section::Type::PreRelease) || r == '+') {
                break;
            }
            cur.value += r;
        }
        if (!cur.value.empty()) {
            if (cur.type == Section::Type::Numeric) {
                cur.value.erase(0, cur.value.find_first_not_of('0') == std::string::npos ? cur.value.size()
                                                                                         : cur.value.find_first_not_of('0'));
            }
            m_sections.push_back(std::move(cur));
        }
    }
}

std::strong_ordering Version::operator<=>(const Version& other) const
{
    const auto size = std::max(m_sections.size(), other.m_sections.size());
    for (std::size_t i = 0; i < size; ++i) {
        const Section a = i < m_sections.size() ? m_sections[i] : Section{};
        const Section b = i < other.m_sections.size() ? other.m_sections[i] : Section{};
        if (const auto cmp = a <=> b; cmp != std::strong_ordering::equal) {
            return cmp;
        }
    }
    return std::strong_ordering::equal;
}

}  // namespace core
