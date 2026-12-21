// SPDX-License-Identifier: GPL-3.0-only
#include "game/LogLevel.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <regex>

namespace game {

namespace {

bool contains(const std::string& text, std::string_view part)
{
    return text.find(part) != std::string::npos;
}

std::optional<core::Level> knownLevel(std::string name)
{
    std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (name == "LAUNCHER") {
        return core::Level::Launcher;
    }
    if (name == "DEBUG" || name == "TRACE") {
        return core::Level::Debug;
    }
    if (name == "INFO" || name == "MESSAGE" || name == "STDOUT") {
        return core::Level::Info;
    }
    if (name == "WARN" || name == "WARNING") {
        return core::Level::Warning;
    }
    if (name == "ERROR" || name == "STDERR" || name == "SEVERE") {
        return core::Level::Error;
    }
    if (name == "FATAL") {
        return core::Level::Fatal;
    }
    return std::nullopt;
}

/// LogParser::guessLevel; nullopt where Prism says "Unknown".
std::optional<core::Level> guessLevel(const std::string& line, core::Level previous)
{
    static const std::regex lineWithLevel(R"(^\[[^\]]+\] \[[^/]+/([^\]]+)\])");
    if (std::smatch match; std::regex_search(line, match, lineWithLevel)) {
        return knownLevel(match[1].str());
    }
    if (contains(line, "[INFO]") || contains(line, "[CONFIG]") || contains(line, "[FINE]") || contains(line, "[FINER]") ||
        contains(line, "[FINEST]")) {
        return core::Level::Info;
    }
    if (contains(line, "[SEVERE]") || contains(line, "[STDERR]")) {
        return core::Level::Error;
    }
    if (contains(line, "[WARNING]")) {
        return core::Level::Warning;
    }
    if (contains(line, "[DEBUG]")) {
        return core::Level::Debug;
    }
    if (contains(line, "Exception: ") || contains(line, "Throwable: ") || line.starts_with("Caused by: ") ||
        line.starts_with("Exception in thread")) {
        return core::Level::Error;
    }
    if (contains(line, "overwriting existing")) {
        return core::Level::Fatal;
    }
    if (line.starts_with("\t") || line.starts_with(" ")) {
        return previous;
    }
    return std::nullopt;
}

}  // namespace

core::Level levelFromName(std::string name)
{
    return knownLevel(std::move(name)).value_or(core::Level::Info);
}

core::Level classifyLine(std::string& line, bool fromStderr, core::Level previous)
{
    if (line.starts_with("!![")) {
        if (const auto end = line.find("]!"); end != std::string::npos) {
            const auto level = knownLevel(line.substr(3, end - 3));
            line.erase(0, end + 2);
            if (level) {
                return *level;
            }
        }
    }
    if (auto level = guessLevel(line, previous)) {
        return *level;
    }
    return fromStderr ? core::Level::Error : core::Level::Info;
}

}  // namespace game
