// SPDX-License-Identifier: GPL-3.0-only
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include <CLI/CLI.hpp>

#include "cli/Cli.h"
#include "core/BuildInfo.h"
#include "core/Config.h"
#include "core/Paths.h"
#include "net/Http.h"
#include "tui/Tui.h"

int main(int argc, char** argv)
{
    CLI::App app{ std::string(core::build::name) + " – a terminal Minecraft launcher", core::build::binaryName };
    app.set_version_flag("-V,--version", std::string(core::build::name) + " " + core::build::version + "\n" + core::build::gitCommit);

    std::optional<std::string> dir;
    std::string launchId;
    game::LaunchOptions options;
    std::vector<std::string> imports;
    std::vector<std::string> positional;
    app.add_option("-d,--dir", dir, "Use a custom path as the data directory ('.' for the current directory)");
    app.add_option("-l,--launch", launchId, "Launch the instance (by ID) and print its log, without the interface");
    app.add_option("-s,--server", options.server, "Join this server on launch (with --launch)");
    app.add_option("-w,--world", options.world, "Open this singleplayer world on launch (with --launch)");
    app.add_option("-a,--profile", options.account, "Use the account with this name (with --launch)");
    app.add_option("-o,--offline", options.offlineName, "Play with this player name (with --launch)");
    app.add_option("-I,--import", imports, "Import an instance from a local path or URL, without the interface");
    app.add_option("URL", positional, "Import the instance(s) at the given URL(s) or paths (same as --import)");
    CLI11_PARSE(app, argc, argv);

    if (launchId.empty() && (!options.server.empty() || !options.world.empty() || !options.account.empty() || !options.offlineName.empty())) {
        std::fputs("--server, --world, --profile and --offline can only be used with --launch.\n", stderr);
        return 1;
    }
    imports.insert(imports.end(), positional.begin(), positional.end());

    auto fail = [](const std::string& message) {
        std::fprintf(stderr, "%s\n", message.c_str());
        return 1;
    };
    if (auto status = core::paths::init(dir ? std::optional<std::filesystem::path>(*dir) : std::nullopt); !status) {
        return fail(status.error());
    }
    if (auto status = core::loadGlobalConfig(); !status) {
        return fail(status.error());
    }
    if (auto status = net::init(); !status) {
        return fail(status.error());
    }

    if (!launchId.empty()) {
        return cli::launch(launchId, options);
    }
    if (!imports.empty()) {
        return cli::importAll(imports);
    }
    return tui::run();
}
