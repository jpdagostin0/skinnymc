// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "meta/LaunchProfile.h"

namespace game {

/// Everything besides the LaunchProfile that goes into the java command line and NewLaunch.jar's launch script.
/// launch() fills it from the instance, its settings, the account and the chosen Java.
struct LaunchContext {
    std::string instanceName;
    std::string instanceId;
    std::filesystem::path instanceDir;
    std::filesystem::path gameDir;
    std::filesystem::path nativesDir;
    std::filesystem::path assetsDir;     ///< ${game_assets}
    std::filesystem::path assetsRoot;    ///< ${assets_root}
    std::filesystem::path librariesDir;  ///< ${library_directory}
    std::filesystem::path javaPath;
    int javaMajor = 0;

    int minMemMiB = 512;
    int maxMemMiB = 1024;
    int permGenMiB = 128;
    std::string jvmArgs;  ///< the JvmArgs setting, split like a shell would
    bool maximized = false;
    int windowWidth = 854;
    int windowHeight = 480;

    std::string playerName;
    std::string uuid;  ///< 32 hex digits
    std::string accessToken = "0";
    std::string userType = "offline";  ///< ${user_type}

    std::string serverAddress;  ///< joins this server when set
    int serverPort = 25565;
    std::string world;  ///< opens this singleplayer world when set (and no server)

    std::vector<std::filesystem::path> launcherJars;  ///< NewLaunch.jar (after NewLaunchLegacy.jar for legacy)
};

/// MinecraftTarget::parse: "host", "host:port", "[ipv6]:port"; Minecraft's own rules (bad ports become 25565).
std::pair<std::string, int> parseServerAddress(const std::string& address);

/// Prism's Commandline::splitArgs: whitespace-separated, '…' and "…" group; inside quotes a backslash escapes
/// only the quote or another backslash (so Windows paths survive), outside it is literal.
std::vector<std::string> splitArgs(const std::string& args);

/// Replaces ${name} with its value from \a tokens; unknown names become empty (as in Prism).
std::string replaceTokens(const std::string& text, const std::map<std::string, std::string>& tokens);

/// Prism's makeProfileVarMapping plus the session tokens.
std::map<std::string, std::string> launchTokens(const meta::LaunchProfile& profile, const LaunchContext& context);

/// "legacy" for profiles with the legacyLaunch/alphaLaunch trait, else "standard".
std::string launcherType(const meta::LaunchProfile& profile);

/// The game arguments: minecraftArguments split on spaces, the tweakers, tokens replaced.
std::vector<std::string> minecraftArguments(const meta::LaunchProfile& profile, const LaunchContext& context);

/// MinecraftInstance::createLaunchScript: what NewLaunch.jar reads from stdin before "launch".
std::string launchScript(const meta::LaunchProfile& profile, const LaunchContext& context);

/// MinecraftInstance::javaArguments: JvmArgs, jar-mod flags, +jvmArgs, agents, memory (and PermGen before Java 8).
std::vector<std::string> javaArguments(const meta::LaunchProfile& profile, const LaunchContext& context);

/// The whole argv: java, javaArguments, -Djava.library.path, -cp <launcher jars + classpath>, the entry point.
std::vector<std::string> commandLine(const meta::LaunchProfile& profile, const LaunchContext& context);

/// MinecraftInstance::getVariables: INST_NAME, INST_ID, INST_DIR, INST_MC_DIR, INST_JAVA, INST_JAVA_ARGS, NO_COLOR.
std::map<std::string, std::string> launchEnvironment(const meta::LaunchProfile& profile, const LaunchContext& context);

}  // namespace game
