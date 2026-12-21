// SPDX-License-Identifier: GPL-3.0-only
#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>

#include "core/BuildInfo.h"
#include "core/Json.h"
#include "core/Paths.h"
#include "game/Java.h"
#include "game/JavaCheck.h"
#include "game/JavaDownload.h"
#include "game/LaunchScript.h"
#include "game/LogLevel.h"
#include "game/Natives.h"
#include "game/Yggdrasil.h"
#include "game/Accounts.h"
#include "net/Http.h"

namespace fs = std::filesystem;

namespace {

const fs::path testData = "/home/jp/.cache/slimtest-create";
const fs::path jdk17 = "/usr/lib/jvm/openjdk17/bin/java";

bool has(const std::vector<std::string>& list, const std::string& value)
{
    return std::ranges::find(list, value) != list.end();
}

/// A LaunchProfile like Prism builds for a modern Fabric instance, without meta.
meta::LaunchProfile fabricProfile()
{
    meta::LaunchProfile profile;
    profile.minecraftVersion = "1.21.4";
    profile.mainClass = "net.fabricmc.loader.impl.launch.knot.KnotClient";
    profile.minecraftArguments =
        "--username ${auth_player_name} --version ${version_name} --gameDir ${game_directory} --assetsDir ${assets_root} "
        "--assetIndex ${assets_index_name} --uuid ${auth_uuid} --accessToken ${auth_access_token} --userType ${user_type} "
        "--versionType ${version_type}";
    profile.jvmArgs = { "-Dlib=${library_directory}" };
    profile.traits = { "FirstThreadOnMacOS", "feature:is_quick_play_multiplayer" };
    profile.assets.id = "19";
    profile.compatibleJavaMajors = { 21 };
    meta::Agent agent;
    agent.library.path = "/libs/agent.jar";
    agent.argument = "x=1";
    profile.agents.push_back(agent);
    return profile;
}

game::LaunchContext context()
{
    game::LaunchContext context;
    context.instanceName = "1.21.4 Fabric";
    context.instanceId = "1.21.4 Fabric";
    context.instanceDir = "/data/instances/1.21.4 Fabric";
    context.gameDir = "/data/instances/1.21.4 Fabric/minecraft";
    context.nativesDir = "/data/instances/1.21.4 Fabric/natives";
    context.assetsDir = "/data/assets";
    context.assetsRoot = "/data/assets";
    context.librariesDir = "/data/libraries";
    context.javaPath = "/usr/bin/java";
    context.javaMajor = 21;
    context.minMemMiB = 4096;
    context.maxMemMiB = 1024;
    context.jvmArgs = "-XX:+UseG1GC \"-Dname=a b\" -Dpath='C:\\x\\y'";
    context.playerName = "Steve";
    context.uuid = "0123456789abcdef0123456789abcdef";
    context.launcherJars = { "/data/cache/jars/NewLaunch.jar" };
    return context;
}

}  // namespace

TEST_CASE("game: Java versions and JavaCheck output")
{
    CHECK(game::java::majorOf("1.8.0_432") == 8);
    CHECK(game::java::majorOf("21.0.5") == 21);
    CHECK(game::java::majorOf("17") == 17);
    CHECK(game::java::majorOf("") == 0);

    const auto install = game::java::parseCheckOutput("/bedrock/strata/x=y\nos.arch=amd64\r\njava.version=21.0.5\njava.vendor=Eclipse Adoptium\n"
                                                      "broken=a=b\n",
                                                      "/x/java");
    REQUIRE(install);
    CHECK(install->major == 21);
    CHECK(install->arch == "amd64");
    CHECK(install->vendor == "Eclipse Adoptium");
    CHECK(install->is64Bit);
    CHECK_FALSE(game::java::parseCheckOutput("os.arch=x86\njava.version=1.8.0_1\n", "/x/java"));
    CHECK_FALSE(game::java::parseCheckOutput("os.arch=x86\njava.version=1.8.0_1\njava.vendor=Oracle\n", "/x/java")->is64Bit);
}

TEST_CASE("game: java check runs JavaCheck.jar and caches the result")
{
    if (!fs::exists(jdk17)) {
        MESSAGE("no JDK 17 at " << jdk17);
        return;
    }
    const auto first = game::java::check(jdk17);
    REQUIRE_MESSAGE(first, first.error());
    CHECK(first->major == 17);
    CHECK(first->is64Bit);
    CHECK_FALSE(first->vendor.empty());

    const auto cache = core::readJson(core::paths::cache() / "java-checks.json");
    REQUIRE(cache);
    CHECK(cache->contains(jdk17.string()));

    const auto start = std::chrono::steady_clock::now();
    const auto second = game::java::check(jdk17);
    REQUIRE(second);
    CHECK(second->version == first->version);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(200));

    CHECK_FALSE(game::java::check("/nonexistent/bin/java"));
}

TEST_CASE("game: findAll finds the Javas on this machine")
{
    const auto candidates = game::java::candidates();
    CHECK_FALSE(candidates.empty());
    core::Job job;
    const auto all = game::java::findAll(job);
    REQUIRE_FALSE(all.empty());
    CHECK(std::ranges::is_sorted(all, std::greater{}, &game::java::Install::major));
    if (fs::exists(jdk17)) {
        CHECK(std::ranges::any_of(all, [](const auto& install) { return install.major == 17; }));
    }
    for (const auto& install : all) {
        MESSAGE(install.path.string() << " " << install.version);
    }
}

TEST_CASE("game: Mojang runtime manifests [net]")
{
    const auto file = net::getJson(std::string(core::build::metaUrl) + "net.minecraft.java/java21.json");
    REQUIRE_MESSAGE(file, file.error());
    const auto runtimes = game::java::parseRuntimes(*file);
    const auto it = std::ranges::find_if(runtimes, [](const auto& runtime) {
        return runtime.runtimeOS == "linux-x64" && runtime.downloadType == "manifest";
    });
    REQUIRE(it != runtimes.end());
    CHECK(it->name == "java-runtime-delta");
    CHECK(it->major == 21);
    CHECK(game::java::runtimeOS() == "linux-x64");

    const auto manifest = net::getJson(it->url);
    REQUIRE(manifest);
    const auto plan = game::java::planManifest(*manifest, "/target");
    REQUIRE(plan);
    CHECK(plan->downloads.size() > 50);
    CHECK(std::ranges::find(plan->executables, fs::path("/target/bin/java")) != plan->executables.end());
    CHECK(std::ranges::all_of(plan->downloads, [](const auto& download) { return download.sha1.size() == 40; }));

    CHECK_FALSE(game::java::planManifest(core::Json{ { "files", { { "../evil", { { "type", "directory" } } } } } }, "/target"));

    // a runtime that is already there is checked file by file, not downloaded again
    const auto existing = testData / "java" / "java-runtime-delta";
    if (fs::exists(existing)) {
        fs::create_directories(core::paths::java());
        fs::copy(existing, core::paths::java() / "java-runtime-delta",
                 fs::copy_options::recursive | fs::copy_options::create_hard_links | fs::copy_options::copy_symlinks);
        core::Job job;
        const auto install = game::java::installRuntime(*it, job);
        REQUIRE_MESSAGE(install, install.error());
        CHECK(install->major == 21);
        CHECK(install->path == core::paths::java() / "java-runtime-delta" / "bin" / "java");
    }
}

TEST_CASE("game: argument splitting, tokens and server addresses")
{
    CHECK(game::splitArgs("  -Xa  \"b c\" 'd \\' e' f\\g \"h\\\\i\" ") ==
          std::vector<std::string>{ "-Xa", "b c", "d ' e", "f\\g", "h\\i" });
    CHECK(game::replaceTokens("${a}-${missing}-${b}${", { { "a", "1" }, { "b", "2" } }) == "1--2${");

    CHECK(game::parseServerAddress("example.org") == std::pair<std::string, int>{ "example.org", 25565 });
    CHECK(game::parseServerAddress("example.org:25570") == std::pair<std::string, int>{ "example.org", 25570 });
    CHECK(game::parseServerAddress("example.org:x") == std::pair<std::string, int>{ "example.org", 25565 });
    CHECK(game::parseServerAddress("[::1]:25570") == std::pair<std::string, int>{ "::1", 25570 });
    CHECK(game::parseServerAddress("[::1]") == std::pair<std::string, int>{ "::1", 25565 });
}

TEST_CASE("game: launch script and java arguments")
{
    const auto profile = fabricProfile();
    auto ctx = context();
    ctx.serverAddress = "example.org";
    ctx.serverPort = 25570;

    const auto script = game::launchScript(profile, ctx);
    CHECK(script.starts_with("mainClass net.fabricmc.loader.impl.launch.knot.KnotClient\nserverAddress example.org\nserverPort 25570\n"
                             "param --username\nparam Steve\n"));
    CHECK(script.find("param --gameDir\nparam /data/instances/1.21.4 Fabric/minecraft\n") != std::string::npos);
    CHECK(script.find("param --accessToken\nparam 0\nparam --userType\nparam offline\n") != std::string::npos);
    CHECK(script.find("windowTitle SkinnyMC: 1.21.4 Fabric\nwindowParams 854x480\n") != std::string::npos);
    CHECK(script.find("userName Steve\nsessionId token:0:0123456789abcdef0123456789abcdef\n") != std::string::npos);
    CHECK(script.find("traits FirstThreadOnMacOS\n") != std::string::npos);
    CHECK(script.ends_with("launcher standard\n"));

    const auto args = game::javaArguments(profile, ctx);
    CHECK(args == std::vector<std::string>{ "-XX:+UseG1GC", "-Dname=a b", "-Dpath=C:\\x\\y", "-Dlib=/data/libraries",
                                            "-javaagent:/libs/agent.jar=x=1", "-Xms1024m", "-Xmx4096m", "-Duser.language=en" });
    ctx.javaMajor = 7;
    CHECK(has(game::javaArguments(profile, ctx), "-XX:PermSize=128m"));

    const auto argv = game::commandLine(profile, ctx);
    CHECK(argv.front() == "/usr/bin/java");
    CHECK(has(argv, "-Djava.library.path=/data/instances/1.21.4 Fabric/natives"));
    CHECK(argv.back() == "org.prismlauncher.EntryPoint");
    CHECK(argv[argv.size() - 2].starts_with("/data/cache/jars/NewLaunch.jar"));

    auto legacy = profile;
    legacy.traits.insert("legacyLaunch");
    ctx.serverAddress.clear();
    ctx.world = "New World";
    ctx.maximized = true;
    const auto legacyScript = game::launchScript(legacy, ctx);
    CHECK(legacyScript.find("worldName New World\n") != std::string::npos);
    CHECK(legacyScript.find("windowParams maximized\n") != std::string::npos);
    CHECK(legacyScript.ends_with("launcher legacy\n"));

    const auto env = game::launchEnvironment(profile, ctx);
    CHECK(env.at("INST_ID") == "1.21.4 Fabric");
    CHECK(env.at("INST_MC_DIR") == "/data/instances/1.21.4 Fabric/minecraft");
    CHECK(env.at("INST_JAVA") == "/usr/bin/java");
    CHECK(env.at("INST_JAVA_ARGS").starts_with("-XX:+UseG1GC -Dname=a b"));
}

TEST_CASE("game: natives are extracted per launch")
{
    const auto jar = testData / "libraries/org/lwjgl/lwjgl-glfw-natives-linux/3.3.2/lwjgl-glfw-natives-linux-3.3.2.jar";
    if (!fs::exists(jar)) {
        MESSAGE("no natives jar at " << jar);
        return;
    }
    const auto target = core::paths::data() / "natives-test";
    fs::create_directories(target);
    { std::ofstream(target / "stale.so") << "old"; }
    meta::Library library;
    library.path = jar;
    library.native = true;
    library.extractExclude = { "META-INF/" };
    REQUIRE(game::extractNatives({ library }, target, 21));
    CHECK_FALSE(fs::exists(target / "stale.so"));
    CHECK_FALSE(fs::exists(target / "META-INF"));
    CHECK(fs::exists(target / "linux/x64/org/lwjgl/glfw/libglfw.so"));

    library.extractExclude.clear();
    REQUIRE(game::extractNatives({ library }, target, 21));
    CHECK(fs::exists(target / "META-INF/MANIFEST.MF"));
    CHECK_FALSE(game::extractNatives({ meta::Library{ .path = "/nonexistent.jar" } }, target, 21));
}

TEST_CASE("game: log levels")
{
    using core::Level;
    std::string line = "[12:00:01] [Render thread/WARN]: Missing sound";
    CHECK(game::classifyLine(line, false, Level::Info) == Level::Warning);
    line = "[12:00:01] [main/INFO] [mixin]: hello";
    CHECK(game::classifyLine(line, true, Level::Info) == Level::Info);
    line = "!![Error]!Something broke";
    CHECK(game::classifyLine(line, false, Level::Info) == Level::Error);
    CHECK(line == "Something broke");
    line = "!![Launcher]!Setting user: Steve";
    CHECK(game::classifyLine(line, false, Level::Info) == Level::Launcher);
    line = "2013-01-01 12:00:00 [SEVERE] old forge";
    CHECK(game::classifyLine(line, false, Level::Info) == Level::Error);
    line = "java.lang.RuntimeException: boom";
    CHECK(game::classifyLine(line, false, Level::Info) == Level::Error);
    line = "\tat net.minecraft.Main.main(Main.java:1)";
    CHECK(game::classifyLine(line, false, Level::Error) == Level::Error);
    line = "plain text";
    CHECK(game::classifyLine(line, false, Level::Warning) == Level::Info);
    CHECK(game::classifyLine(line, true, Level::Info) == Level::Error);
    CHECK(game::levelFromName("warn") == Level::Warning);
    CHECK(game::levelFromName("FATAL") == Level::Fatal);
}

TEST_CASE("game: authlib-injector API locations resolve like URLs")
{
    using game::yggdrasil::resolveUrl;
    CHECK(resolveUrl("https://ely.by", "https://account.ely.by/api/authlib-injector") == "https://account.ely.by/api/authlib-injector");
    CHECK(resolveUrl("https://authserver.ely.by/x/y", "/api/authlib-injector") == "https://authserver.ely.by/api/authlib-injector");
    CHECK(resolveUrl("https://drasl.example.com", "authlib-injector") == "https://drasl.example.com/authlib-injector");
    CHECK(resolveUrl("https://a.example/b/c", "d") == "https://a.example/b/d");
    CHECK(resolveUrl("https://a.example/b", "//c.example/d") == "https://c.example/d");
}

TEST_CASE("game: Ely.by login and Loki [net]")
{
    const auto root = game::accounts::apiRoot("ely.by");
    REQUIRE_MESSAGE(root, root.error());
    CHECK(*root == game::accounts::s_elyBy);
    // Ely.by's own discovery header leads to the same API
    const auto found = game::accounts::apiRoot("https://authserver.ely.by");
    REQUIRE_MESSAGE(found, found.error());
    CHECK(*found == "https://authserver.ely.by/api/authlib-injector");

    // a wrong password is refused by the server with its own message, not a transport error
    const auto login = game::yggdrasil::authenticate(*root, "skinnymc-test-nobody", "wrong", "0123456789abcdef0123456789abcdef", nullptr);
    REQUIRE_FALSE(login);
    MESSAGE("Ely.by says: " << login.error());
    CHECK(login.error().find("answered") == std::string::npos);

    const auto metadata = game::yggdrasil::metadata(*root, nullptr);
    REQUIRE_MESSAGE(metadata, metadata.error());
    CHECK(metadata->size() > 100);

    core::Job job;
    const auto jar = game::yggdrasil::lokiJar(job);
    REQUIRE_MESSAGE(jar, jar.error());
    CHECK(jar->filename().string().starts_with("Loki-"));
    CHECK(fs::file_size(*jar) > 100000);
}
