// SPDX-License-Identifier: GPL-3.0-only
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>

#include "core/Config.h"
#include "core/Paths.h"
#include "net/Http.h"

/// Tests run against a scratch data directory.
int main(int argc, char** argv)
{
    const auto dir = std::filesystem::temp_directory_path() / ("skinny-tests-" + std::to_string(::getpid()));
    (void)core::paths::init(dir);
    (void)core::loadGlobalConfig();
    (void)net::init();
    doctest::Context context(argc, argv);
    const int result = context.run();
    std::filesystem::remove_all(dir);
    return result;
}
