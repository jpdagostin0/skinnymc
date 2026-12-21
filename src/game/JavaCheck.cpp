// SPDX-License-Identifier: GPL-3.0-only
#include "game/JavaCheck.h"

#include <cstdlib>
#include <map>
#include <mutex>
#include <sstream>

#include <unistd.h>

#include "core/Embedded.h"
#include "core/Json.h"
#include "core/Paths.h"

extern char** environ;

namespace game::java {

namespace fs = std::filesystem;

namespace {

std::string trim(std::string_view text)
{
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string_view::npos) {
        return {};
    }
    const auto end = text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(begin, end - begin + 1));
}

bool is64BitArch(const std::string& arch)
{
    return arch == "x86_64" || arch == "amd64" || arch == "aarch64" || arch == "arm64" || arch == "riscv64" || arch == "ppc64le" ||
           arch == "ppc64";
}

std::mutex s_cacheMutex;

fs::path cacheFile()
{
    return core::paths::cache() / "java-checks.json";
}

std::int64_t modificationTime(const fs::path& file)
{
    std::error_code error;
    const auto time = fs::last_write_time(file, error);
    if (error) {
        return -1;
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count();
}

core::Json toJson(const Install& install, std::int64_t mtime)
{
    return { { "mtime", mtime },          { "version", install.version }, { "arch", install.arch },
             { "vendor", install.vendor }, { "is64Bit", install.is64Bit } };
}

std::optional<Install> cached(const fs::path& java, std::int64_t mtime)
{
    std::lock_guard lock(s_cacheMutex);
    auto json = core::readJson(cacheFile());
    if (!json || !json->is_object()) {
        return std::nullopt;
    }
    const auto it = json->find(java.string());
    if (it == json->end() || core::value<std::int64_t>(*it, "mtime", -2) != mtime) {
        return std::nullopt;
    }
    Install install;
    install.path = java;
    install.version = core::value<std::string>(*it, "version");
    install.major = majorOf(install.version);
    install.arch = core::value<std::string>(*it, "arch");
    install.vendor = core::value<std::string>(*it, "vendor");
    install.is64Bit = core::value<bool>(*it, "is64Bit", true);
    if (install.version.empty()) {
        return std::nullopt;
    }
    return install;
}

void store(const Install& install, std::int64_t mtime)
{
    std::lock_guard lock(s_cacheMutex);
    auto json = core::readJson(cacheFile());
    core::Json out = json && json->is_object() ? *json : core::Json::object();
    out[install.path.string()] = toJson(install, mtime);
    (void)core::writeJson(cacheFile(), out);
}

}  // namespace

int majorOf(std::string_view version)
{
    // "1.8.0_432" names Java 8; from 9 on the first number is the major
    if (version.starts_with("1.")) {
        version.remove_prefix(2);
    }
    int major = 0;
    for (const char c : version) {
        if (c < '0' || c > '9') {
            break;
        }
        major = major * 10 + (c - '0');
    }
    return major;
}

core::Result<Install> parseCheckOutput(std::string_view output, const fs::path& java)
{
    std::map<std::string, std::string> results;
    std::istringstream lines{ std::string(output) };
    for (std::string line; std::getline(lines, line);) {
        line = trim(line);
        // GH-4125: Bedrock Linux prints garbage into stdout
        if (line.find("/bedrock/strata") != std::string::npos) {
            continue;
        }
        const auto equals = line.find('=');
        // Prism splits on every '=' and wants exactly two non-empty parts
        if (equals == std::string::npos || equals == 0 || equals + 1 == line.size() || line.find('=', equals + 1) != std::string::npos) {
            continue;
        }
        results[line.substr(0, equals)] = line.substr(equals + 1);
    }
    if (!results.contains("os.arch") || !results.contains("java.version") || !results.contains("java.vendor")) {
        return core::fail("Java at " + java.string() + " didn't report its version.");
    }
    Install install;
    install.path = java;
    install.version = results["java.version"];
    install.major = majorOf(install.version);
    install.arch = results["os.arch"];
    install.vendor = results["java.vendor"];
    install.is64Bit = is64BitArch(install.arch);
    return install;
}

fs::path resolveExecutable(const std::string& program)
{
    std::error_code error;
    if (program.empty()) {
        return {};
    }
    if (program.find('/') != std::string::npos) {
        const fs::path path(program);
        return fs::is_regular_file(path, error) ? fs::absolute(path, error) : fs::path();
    }
    const char* pathVariable = std::getenv("PATH");
    std::istringstream dirs(pathVariable ? pathVariable : "/usr/local/bin:/usr/bin:/bin");
    for (std::string dir; std::getline(dirs, dir, ':');) {
        if (dir.empty()) {
            continue;
        }
        const auto candidate = fs::path(dir) / program;
        if (fs::is_regular_file(candidate, error) && ::access(candidate.c_str(), X_OK) == 0) {
            return candidate;
        }
    }
    return {};
}

void cleanEnvironment(core::ProcessOptions& options)
{
    static constexpr const char* ignored[] = { "JAVA_ARGS",     "CLASSPATH",    "CONFIGPATH",       "JAVA_HOME",
                                               "JRE_HOME",      "_JAVA_OPTIONS", "JAVA_OPTIONS",    "JAVA_TOOL_OPTIONS" };
    for (const char* name : ignored) {
        options.unsetEnv.emplace_back(name);
    }
    for (char** entry = environ; entry && *entry; ++entry) {
        const std::string_view variable(*entry);
        if (variable.starts_with("LAUNCHER_")) {
            options.unsetEnv.emplace_back(variable.substr(0, variable.find('=')));
        }
    }
    // IBus (a Linux input method framework) breaks Minecraft's keyboard input
    if (const char* modifiers = std::getenv("XMODIFIERS")) {
        std::string value(modifiers);
        static constexpr std::string_view ibus = "@im=ibus";
        if (const auto at = value.find(ibus); at != std::string::npos) {
            value.erase(at, ibus.size());
            options.env["XMODIFIERS"] = value;
        }
    }
}

core::Result<Install> check(const fs::path& java)
{
    const auto executable = resolveExecutable(java.string());
    if (executable.empty()) {
        return core::fail("There is no Java at " + java.string() + ".");
    }
    std::error_code error;
    const auto real = fs::canonical(executable, error);
    const auto mtime = modificationTime(error ? executable : real);
    if (auto hit = cached(executable, mtime)) {
        return *hit;
    }

    auto checker = core::embedded::extract("JavaCheck.jar");
    if (!checker) {
        return core::fail(checker.error());
    }
    core::ProcessOptions options;
    options.argv = { executable.string(), "-jar", checker->string() };
    cleanEnvironment(options);
    auto run = core::runCapture(std::move(options), std::chrono::seconds(15));
    if (!run) {
        return core::fail("Couldn't run Java at " + executable.string() + ": " + run.error());
    }
    if (run->first != 0) {
        return core::fail("Java at " + executable.string() + " failed to start (exit code " + std::to_string(run->first) + ").");
    }
    auto install = parseCheckOutput(run->second, executable);
    if (install) {
        store(*install, mtime);
    }
    return install;
}

}  // namespace game::java
