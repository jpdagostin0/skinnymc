// SPDX-License-Identifier: GPL-3.0-only
#include "core/Ini.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "core/Fs.h"

namespace core {

namespace {

int hexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void appendUtf8(std::string& out, unsigned code)
{
    if (code < 0x80) {
        out += static_cast<char>(code);
    } else if (code < 0x800) {
        out += static_cast<char>(0xC0 | (code >> 6));
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (code >> 12));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    }
}

void chopTrailingSpaces(std::string& s, std::size_t limit)
{
    while (s.size() > limit && (s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
}

/// QSettingsPrivate::iniUnescapedStringList; a list comes back joined with ", ".
std::string unescapeValue(std::string_view str)
{
    std::vector<std::string> list;
    std::string current;
    bool isList = false;
    bool inQuotes = false;
    bool quoted = false;
    std::size_t i = 0;
    std::size_t chopLimit = 0;
    auto skipSpaces = [&] {
        while (i < str.size() && (str[i] == ' ' || str[i] == '\t')) {
            ++i;
        }
        chopLimit = current.size();
    };
    skipSpaces();
    while (i < str.size()) {
        const char ch = str[i];
        if (ch == '\\') {
            if (++i >= str.size()) {
                break;
            }
            const char e = str[i++];
            static constexpr std::pair<char, char> s_codes[] = { { 'a', '\a' }, { 'b', '\b' }, { 'f', '\f' }, { 'n', '\n' },
                                                                 { 'r', '\r' }, { 't', '\t' }, { 'v', '\v' }, { '"', '"' },
                                                                 { '?', '?' }, { '\'', '\'' }, { '\\', '\\' } };
            if (auto it = std::ranges::find(s_codes, e, &std::pair<char, char>::first); it != std::end(s_codes)) {
                current += it->second;
            } else if (e == 'x') {
                unsigned value = 0;
                while (i < str.size() && hexValue(str[i]) >= 0) {
                    value = value * 16 + static_cast<unsigned>(hexValue(str[i++]));
                }
                appendUtf8(current, value);
            } else if (e >= '0' && e <= '7') {
                unsigned value = static_cast<unsigned>(e - '0');
                while (i < str.size() && str[i] >= '0' && str[i] <= '7') {
                    value = value * 8 + static_cast<unsigned>(str[i++] - '0');
                }
                appendUtf8(current, value);
            } else if (e == '\n' || e == '\r') {
                if (i < str.size() && (str[i] == '\n' || str[i] == '\r') && str[i] != e) {
                    ++i;
                }
            }
            chopLimit = current.size();
        } else if (ch == '"') {
            ++i;
            quoted = true;
            inQuotes = !inQuotes;
            if (!inQuotes) {
                skipSpaces();
            }
        } else if (ch == ',' && !inQuotes) {
            if (!quoted) {
                chopTrailingSpaces(current, chopLimit);
            }
            isList = true;
            list.push_back(std::move(current));
            current.clear();
            quoted = false;
            ++i;
            skipSpaces();
        } else {
            std::size_t j = i + 1;
            while (j < str.size() && str[j] != '\\' && str[j] != '"' && (str[j] != ',' || inQuotes)) {
                ++j;
            }
            current.append(str.substr(i, j - i));
            i = j;
        }
    }
    if (!quoted) {
        chopTrailingSpaces(current, chopLimit);
    }
    if (isList) {
        list.push_back(std::move(current));
        std::string joined;
        for (std::size_t k = 0; k < list.size(); ++k) {
            joined += (k ? ", " : "") + list[k];
        }
        return joined;
    }
    // QSettings' stringToVariant: "@@x" is "@x"; other @-types (ByteArray, Invalid) aren't used for our keys
    if (current.starts_with("@@")) {
        current.erase(0, 1);
    } else if (current.starts_with("@String(") && current.ends_with(')')) {
        current = current.substr(8, current.size() - 9);
    } else if (current == "@Invalid()") {
        current.clear();
    }
    return current;
}

/// QSettingsPrivate::iniEscapedString (UTF-8 passes through).
std::string escapeValue(std::string str)
{
    if (str.starts_with('@')) {
        str.insert(0, 1, '@');
    }
    std::string out;
    bool needsQuotes = false;
    bool escapeNextIfHex = false;
    for (const char c : str) {
        const auto ch = static_cast<unsigned char>(c);
        if (ch == ';' || ch == ',' || ch == '=') {
            needsQuotes = true;
        }
        if (escapeNextIfHex && hexValue(c) >= 0) {
            char buffer[8];
            std::snprintf(buffer, sizeof buffer, "\\x%x", ch);
            out += buffer;
            continue;
        }
        escapeNextIfHex = false;
        switch (ch) {
            case '\0': out += "\\0"; escapeNextIfHex = true; break;
            case '\a': out += "\\a"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\v': out += "\\v"; break;
            case '"':
            case '\\': out += '\\'; out += c; break;
            default:
                if (ch <= 0x1F) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof buffer, "\\x%x", ch);
                    out += buffer;
                    escapeNextIfHex = true;
                } else {
                    out += c;
                }
        }
    }
    if (needsQuotes || (!out.empty() && (out.front() == ' ' || out.back() == ' '))) {
        out = '"' + out + '"';
    }
    return out;
}

/// QSettingsPrivate::iniUnescapedKey: "\" is "/", %XX and %UXXXX are characters.
std::string unescapeKey(std::string_view key)
{
    std::string out;
    for (std::size_t i = 0; i < key.size();) {
        if (key[i] == '\\') {
            out += '/';
            ++i;
        } else if (key[i] == '%' && i + 1 < key.size()) {
            const bool wide = key[i + 1] == 'U';
            const std::size_t first = i + 1 + (wide ? 1 : 0);
            const std::size_t digits = wide ? 4 : 2;
            unsigned value = 0;
            bool ok = first + digits <= key.size();
            for (std::size_t k = 0; ok && k < digits; ++k) {
                const int h = hexValue(key[first + k]);
                ok = h >= 0;
                value = value * 16 + static_cast<unsigned>(std::max(h, 0));
            }
            if (ok) {
                appendUtf8(out, value);
                i = first + digits;
            } else {
                out += '%';
                ++i;
            }
        } else {
            out += key[i++];
        }
    }
    return out;
}

/// QSettingsPrivate::iniEscapedKey for ASCII keys (ours are).
std::string escapeKey(std::string_view key)
{
    std::string out;
    for (const char c : key) {
        const auto ch = static_cast<unsigned char>(c);
        if (c == '/') {
            out += '\\';
        } else if (std::isalnum(ch) || c == '_' || c == '-' || c == '.') {
            out += c;
        } else {
            char buffer[4];
            std::snprintf(buffer, sizeof buffer, "%%%02X", ch);
            out += buffer;
        }
    }
    return out;
}

std::string_view trim(std::string_view s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

}  // namespace

Ini Ini::parse(std::string_view data)
{
    Ini ini;
    if (data.starts_with("\xef\xbb\xbf")) {
        data.remove_prefix(3);
    }
    std::string section;
    std::size_t pos = 0;
    while (pos < data.size()) {
        // QConfFileSettingsPrivate::readIniLine: a line ends at an unquoted newline; an unquoted ';' starts a
        // comment; a backslash escapes the next character (also a newline)
        std::size_t equals = std::string_view::npos;
        bool inQuotes = false;
        std::size_t end = pos;
        for (; end < data.size(); ++end) {
            const char ch = data[end];
            if (ch == '\\' && end + 1 < data.size()) {
                ++end;
            } else if (ch == '"') {
                inQuotes = !inQuotes;
            } else if (!inQuotes && (ch == '\n' || ch == '\r' || ch == ';')) {
                break;
            } else if (ch == '=' && !inQuotes && equals == std::string_view::npos) {
                equals = end;
            }
        }
        const std::string_view line = data.substr(pos, end - pos);
        pos = end;
        if (pos < data.size() && data[pos] == ';') {
            pos = std::min(data.size(), data.find_first_of("\r\n", pos));
        }
        if (pos < data.size()) {
            ++pos;
        }
        const auto trimmed = trim(line);
        if (trimmed.empty()) {
            continue;
        }
        if (trimmed.front() == '[') {
            const auto close = trimmed.find(']');
            const auto name = trim(trimmed.substr(1, close == std::string_view::npos ? std::string_view::npos : close - 1));
            std::string lower(name);
            std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower == "general") {
                section.clear();
            } else {
                section = (lower == "%general" ? std::string(name.substr(1)) : unescapeKey(name)) + "/";
            }
            continue;
        }
        if (equals == std::string_view::npos) {
            continue;
        }
        const auto split = equals - (line.data() - data.data());
        ini.m_values[section + unescapeKey(trim(line.substr(0, split)))] = unescapeValue(line.substr(split + 1));
    }
    return ini;
}

Result<Ini> Ini::load(const std::filesystem::path& file)
{
    std::error_code error;
    if (!std::filesystem::exists(file, error)) {
        return Ini{};
    }
    auto text = fs::readText(file);
    if (!text) {
        return fail(text.error());
    }
    return parse(*text);
}

std::string Ini::serialize() const
{
    std::map<std::string, std::map<std::string, std::string>> sections;
    for (const auto& [key, value] : m_values) {
        const auto slash = key.find('/');
        if (slash == std::string::npos) {
            sections[""][key] = value;
        } else {
            sections[key.substr(0, slash)][key.substr(slash + 1)] = value;
        }
    }
    std::string out;
    bool first = true;
    for (const auto& [name, keys] : sections) {
        if (!first) {
            out += '\n';
        }
        first = false;
        out += name.empty() ? "[General]" : "[" + escapeKey(name) + "]";
        out += '\n';
        for (const auto& [key, value] : keys) {
            out += escapeKey(key) + "=" + escapeValue(value) + "\n";
        }
    }
    return out;
}

Status Ini::save(const std::filesystem::path& file) const
{
    return fs::writeAtomic(file, serialize());
}

std::optional<std::string> Ini::get(const std::string& key) const
{
    if (const auto it = m_values.find(key); it != m_values.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::string Ini::get(const std::string& key, std::string fallback) const
{
    const auto value = get(key);
    return value ? *value : std::move(fallback);
}

void Ini::set(const std::string& key, std::string value)
{
    m_values[key] = std::move(value);
}

void Ini::remove(const std::string& key)
{
    m_values.erase(key);
}

}  // namespace core
