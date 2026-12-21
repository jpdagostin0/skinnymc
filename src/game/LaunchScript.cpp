// SPDX-License-Identifier: GPL-3.0-only
#include "game/LaunchScript.h"

#include <algorithm>
#include <cctype>

#include "core/BuildInfo.h"

namespace game {

std::pair<std::string, int> parseServerAddress(const std::string& address)
{
    std::vector<std::string> split;
    for (std::size_t position = 0;;) {
        const auto colon = address.find(':', position);
        split.push_back(address.substr(position, colon == std::string::npos ? std::string::npos : colon - position));
        if (colon == std::string::npos) {
            break;
        }
        position = colon + 1;
    }
    if (address.starts_with("[")) {
        if (const auto bracket = address.find(']'); bracket != std::string::npos && bracket > 0) {
            const auto ipv6 = address.substr(1, bracket - 1);
            auto port = address.substr(bracket + 1);
            std::erase_if(port, [](unsigned char c) { return std::isspace(c); });
            if (port.starts_with(":") && !ipv6.empty()) {
                split = { ipv6, port.substr(1) };
            } else {
                split = { ipv6 };
            }
        }
    }
    if (split.size() > 2) {
        split = { address };
    }
    int port = 25565;
    if (split.size() > 1) {
        // QString::toUInt into a quint16: digits only, and it has to fit
        const auto& text = split[1];
        const bool digits = !text.empty() && text.size() <= 5 && std::ranges::all_of(text, [](unsigned char c) { return std::isdigit(c); });
        if (digits && std::stoi(text) <= 65535) {
            port = std::stoi(text);
        }
    }
    return { split[0], port };
}

std::vector<std::string> splitArgs(const std::string& args)
{
    std::vector<std::string> argv;
    std::string current;
    bool escape = false;
    char inQuotes = 0;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const char c = args[i];
        if (escape) {
            current += c;
            escape = false;
        } else if (inQuotes) {
            if (c == '\\' && i + 1 < args.size() && (args[i + 1] == inQuotes || args[i + 1] == '\\')) {
                escape = true;
            } else if (c == inQuotes) {
                inQuotes = 0;
            } else {
                current += c;
            }
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            if (!current.empty()) {
                argv.push_back(std::move(current));
                current.clear();
            }
        } else if (c == '"' || c == '\'') {
            inQuotes = c;
        } else {
            current += c;
        }
    }
    if (!current.empty()) {
        argv.push_back(std::move(current));
    }
    return argv;
}

std::string replaceTokens(const std::string& text, const std::map<std::string, std::string>& tokens)
{
    std::string out;
    std::size_t position = 0;
    while (true) {
        const auto start = text.find("${", position);
        // Prism's regex needs at least one character between the braces
        const auto end = start == std::string::npos ? std::string::npos : text.find('}', start + 3);
        if (end == std::string::npos) {
            out.append(text, position);
            return out;
        }
        out.append(text, position, start - position);
        if (const auto it = tokens.find(text.substr(start + 2, end - start - 2)); it != tokens.end()) {
            out += it->second;
        }
        position = end + 1;
    }
}

std::map<std::string, std::string> launchTokens(const meta::LaunchProfile& profile, const LaunchContext& context)
{
    std::map<std::string, std::string> tokens;
    tokens["profile_name"] = context.instanceName;
    tokens["version_name"] = profile.minecraftVersion;
    tokens["version_type"] = "";
    tokens["game_directory"] = context.gameDir.string();
    tokens["game_assets"] = context.assetsDir.string();
    tokens["assets_root"] = context.assetsRoot.string();
    tokens["assets_index_name"] = profile.assets.id;
    tokens["library_directory"] = context.librariesDir.string();
    tokens["classpath_separator"] = ":";

    tokens["auth_access_token"] = context.accessToken;
    tokens["auth_session"] = context.accessToken.empty() ? "-" : "token:" + context.accessToken + ":" + context.uuid;
    tokens["auth_player_name"] = context.playerName;
    tokens["auth_uuid"] = context.uuid;
    tokens["user_properties"] = "{}";
    tokens["user_type"] = context.userType;
    return tokens;
}

std::string launcherType(const meta::LaunchProfile& profile)
{
    return profile.traits.contains("legacyLaunch") || profile.traits.contains("alphaLaunch") ? "legacy" : "standard";
}

std::vector<std::string> minecraftArguments(const meta::LaunchProfile& profile, const LaunchContext& context)
{
    std::vector<std::string> args;
    std::size_t position = 0;
    const auto& text = profile.minecraftArguments;
    while (position < text.size()) {
        const auto space = text.find(' ', position);
        const auto end = space == std::string::npos ? text.size() : space;
        if (end > position) {
            args.push_back(text.substr(position, end - position));
        }
        position = end + 1;
    }
    for (const auto& tweaker : profile.tweakers) {
        args.push_back("--tweakClass");
        args.push_back(tweaker);
    }
    const auto tokens = launchTokens(profile, context);
    for (auto& arg : args) {
        arg = replaceTokens(arg, tokens);
    }
    return args;
}

std::string launchScript(const meta::LaunchProfile& profile, const LaunchContext& context)
{
    std::string script;
    const auto line = [&script](std::string_view key, std::string_view value) {
        script.append(key).append(" ").append(value).append("\n");
    };
    if (!profile.mainClass.empty()) {
        line("mainClass", profile.mainClass);
    }
    if (!profile.appletClass.empty()) {
        line("appletClass", profile.appletClass);
    }
    if (!context.serverAddress.empty()) {
        line("serverAddress", context.serverAddress);
        line("serverPort", std::to_string(context.serverPort));
    } else if (!context.world.empty()) {
        line("worldName", context.world);
    }
    for (const auto& param : minecraftArguments(profile, context)) {
        line("param", param);
    }
    line("windowTitle", std::string(core::build::name) + ": " + context.instanceName);
    line("windowParams", context.maximized ? std::string("maximized")
                                           : std::to_string(context.windowWidth) + "x" + std::to_string(context.windowHeight));
    line("launcherBrand", core::build::name);
    line("launcherVersion", core::build::version);
    line("instanceName", context.instanceName);
    line("instanceIconKey", context.instanceName);
    line("instanceIconPath", "icon.png");
    line("userName", context.playerName);
    line("sessionId", launchTokens(profile, context)["auth_session"]);
    for (const auto& trait : profile.traits) {
        line("traits", trait);
    }
    line("launcher", launcherType(profile));
    return script;
}

std::vector<std::string> javaArguments(const meta::LaunchProfile& profile, const LaunchContext& context)
{
    // custom arguments first: the ones that follow win where the JVM takes the last occurrence
    auto args = splitArgs(context.jvmArgs);
    if (!profile.jarMods.empty()) {
        args.push_back("-Dfml.ignoreInvalidMinecraftCertificates=true");
        args.push_back("-Dfml.ignorePatchDiscrepancies=true");
    }
    const auto tokens = launchTokens(profile, context);
    for (const auto& item : profile.jvmArgs) {
        args.push_back(replaceTokens(item, tokens));
    }
    for (const auto& agent : profile.agents) {
        args.push_back("-javaagent:" + agent.library.path.string() + (agent.argument.empty() ? "" : "=" + agent.argument));
    }
#if defined(__APPLE__)
    if (profile.traits.contains("FirstThreadOnMacOS")) {
        args.push_back("-XstartOnFirstThread");
    }
#endif
    const int low = std::min(context.minMemMiB, context.maxMemMiB);
    const int high = std::max(context.minMemMiB, context.maxMemMiB);
    args.push_back("-Xms" + std::to_string(low) + "m");
    args.push_back("-Xmx" + std::to_string(high) + "m");
    // the permanent generation was replaced by Metaspace in Java 8; older JVMs need room for Forge's classes
    if (context.javaMajor > 0 && context.javaMajor < 8 && context.permGenMiB > 0) {
        args.push_back("-XX:PermSize=" + std::to_string(context.permGenMiB) + "m");
    }
    args.push_back("-Duser.language=en");
    return args;
}

std::vector<std::string> commandLine(const meta::LaunchProfile& profile, const LaunchContext& context)
{
    std::vector<std::string> argv{ context.javaPath.string() };
    for (auto& arg : javaArguments(profile, context)) {
        argv.push_back(std::move(arg));
    }
    argv.push_back("-Djava.library.path=" + context.nativesDir.string());
    std::string classpath;
    const auto append = [&classpath](const std::filesystem::path& path) {
        classpath += (classpath.empty() ? "" : ":") + path.string();
    };
    for (const auto& jar : context.launcherJars) {
        append(jar);
    }
    for (const auto& jar : profile.classpath()) {
        append(jar);
    }
    argv.push_back("-cp");
    argv.push_back(classpath);
    argv.push_back("org.prismlauncher.EntryPoint");
    return argv;
}

std::map<std::string, std::string> launchEnvironment(const meta::LaunchProfile& profile, const LaunchContext& context)
{
    std::string javaArgs;
    for (const auto& arg : javaArguments(profile, context)) {
        javaArgs += (javaArgs.empty() ? "" : " ") + arg;
    }
    return {
        { "INST_NAME", context.instanceName },
        { "INST_ID", context.instanceId },
        { "INST_DIR", context.instanceDir.string() },
        { "INST_MC_DIR", context.gameDir.string() },
        { "INST_JAVA", context.javaPath.string() },
        { "INST_JAVA_ARGS", javaArgs },
        { "NO_COLOR", "1" },
    };
}

}  // namespace game
