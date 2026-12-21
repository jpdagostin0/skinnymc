// SPDX-License-Identifier: GPL-3.0-only
#include "core/Paths.h"

#include <cstdlib>
#include <system_error>

#include "core/Config.h"

namespace core::paths {

namespace {
fs::path g_data;

fs::path fromEnv(const char* name)
{
    const char* value = std::getenv(name);
    return value && *value ? fs::path(value) : fs::path();
}
}  // namespace

Status init(const std::optional<fs::path>& dirOption)
{
    fs::path dir;
    if (dirOption) {
        dir = *dirOption;
    } else if (auto env = fromEnv("SKINNYMC_DATA_DIR"); !env.empty()) {
        dir = env;
    } else if (auto xdg = fromEnv("XDG_DATA_HOME"); !xdg.empty()) {
        dir = xdg / "SkinnyMC";
    } else if (auto home = fromEnv("HOME"); !home.empty()) {
        dir = home / ".local" / "share" / "SkinnyMC";
    } else {
        return fail("Couldn't find a data directory: HOME isn't set. Pass one with --dir.");
    }
    std::error_code error;
    dir = fs::absolute(dir, error);
    fs::create_directories(dir, error);
    if (error) {
        return fail("Couldn't create the data directory " + dir.string() + ": " + error.message() + ".");
    }
    g_data = fs::weakly_canonical(dir, error);
    return {};
}

const fs::path& data()
{
    return g_data;
}

fs::path instances()
{
    const auto setting = globalConfig().getString("InstanceDir");
    return setting.empty() ? g_data / "instances" : g_data / setting;
}

fs::path libraries() { return g_data / "libraries"; }
fs::path assets() { return g_data / "assets"; }
fs::path meta() { return g_data / "meta"; }
fs::path cache() { return g_data / "cache"; }
fs::path java() { return g_data / "java"; }
fs::path logs() { return g_data / "logs"; }
fs::path config() { return g_data / "skinnymc.cfg"; }
fs::path accounts() { return g_data / "accounts.json"; }

}  // namespace core::paths
