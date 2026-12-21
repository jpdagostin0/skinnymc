// SPDX-License-Identifier: GPL-3.0-only
#include "game/Launch.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <thread>

#include <signal.h>

#include "core/Config.h"
#include "core/Embedded.h"
#include "core/Fs.h"
#include "core/Paths.h"
#include "game/Accounts.h"
#include "game/Java.h"
#include "game/JavaCheck.h"
#include "game/LaunchScript.h"
#include "game/LogLevel.h"
#include "game/Yggdrasil.h"
#include "game/Natives.h"
#include "meta/LaunchProfile.h"

namespace game {

namespace {

std::int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

int intSetting(const instances::Instance& instance, const std::string& key, int fallback)
{
    const auto text = instance.setting(key);
    char* end = nullptr;
    const long value = std::strtol(text.c_str(), &end, 10);
    return text.empty() || *end ? fallback : static_cast<int>(value);
}

/// The waiter thread is the only one touching the Process (its waitpid calls aren't safe to share); kill() signals
/// the pid directly while the game hasn't been reaped yet.
class ProcessSession final : public GameSession {
   public:
    ProcessSession(std::unique_ptr<core::Process> process, instances::Instance& instance, std::int64_t startMs)
        : m_process(std::move(process)), m_pid(m_process->pid())
    {
        m_waiter = std::jthread([this, &instance, startMs] {
            const int code = m_process->wait();
            instance.recordLaunch(startMs, (nowMs() - startMs) / 1000);
            {
                std::lock_guard lock(m_mutex);
                m_exit = code;
            }
            m_exited.notify_all();
        });
    }

    /// Doesn't kill the game: like Prism, closing the launcher leaves it running; this waits for it to end.
    ~ProcessSession() override
    {
        if (m_killer.joinable()) {
            m_killer.join();
        }
        if (m_waiter.joinable()) {
            m_waiter.join();
        }
    }

    int pid() const override { return m_pid; }

    bool running() override
    {
        std::lock_guard lock(m_mutex);
        return !m_exit;
    }

    void kill() override
    {
        std::lock_guard lock(m_mutex);
        if (m_exit || m_killer.joinable()) {
            return;
        }
        ::kill(m_pid, SIGTERM);
        m_killer = std::jthread([this] {
            std::unique_lock lock(m_mutex);
            if (!m_exited.wait_for(lock, std::chrono::seconds(5), [this] { return m_exit.has_value(); })) {
                ::kill(m_pid, SIGKILL);
            }
        });
    }

    int wait() override
    {
        std::unique_lock lock(m_mutex);
        m_exited.wait(lock, [this] { return m_exit.has_value(); });
        return *m_exit;
    }

   private:
    std::unique_ptr<core::Process> m_process;
    int m_pid;
    std::mutex m_mutex;
    std::condition_variable m_exited;
    std::optional<int> m_exit;
    std::jthread m_killer;
    std::jthread m_waiter;
};

/// The player: --offline name, else the named or active account, else Prism's fallback offline name.
core::Result<accounts::Session> player(const LaunchOptions& options, core::Job& job)
{
    if (!options.offlineName.empty()) {
        return accounts::Session{ options.offlineName, accounts::offlineUuid(options.offlineName) };
    }
    if (!options.account.empty()) {
        if (auto all = accounts::load()) {
            for (const auto& account : *all) {
                if (account.name == options.account || account.uuid == options.account) {
                    return accounts::session(account, job);
                }
            }
        }
        job.warn("There is no account named " + options.account + "; using the active one.");
    }
    if (auto account = accounts::active()) {
        return accounts::session(*account, job);
    }
    auto name = core::globalConfig().getString("LastOfflinePlayerName");
    if (name.empty()) {
        name = "Player";
    }
    job.warn("There is no account; playing as " + name + ".");
    return accounts::Session{ name, accounts::offlineUuid(name) };
}

/// Points the game at the account's server with a Yggdrasil agent, as Fjord does: an authlib-injector or Loki
/// component the instance has gets the server as its argument; otherwise Loki (which works on every Minecraft
/// version) is downloaded and added.
core::Status addYggdrasilAgent(meta::LaunchProfile& profile, const accounts::Session& session, core::Job& job)
{
    auto it = std::ranges::find_if(profile.agents, [](const meta::Agent& agent) {
        return agent.library.name.starts_with("org.unmojang:Loki:") || agent.library.name.starts_with("moe.yushi:authlibinjector:");
    });
    if (it == profile.agents.end()) {
        auto jar = yggdrasil::lokiJar(job);
        if (!jar) {
            return core::fail("Couldn't get the Loki agent, which " + session.name + "'s account needs: " + jar.error());
        }
        meta::Agent loki;
        loki.library.name = "org.unmojang:Loki";
        loki.library.path = *jar;
        profile.agents.push_back(std::move(loki));
        it = std::prev(profile.agents.end());
    }
    if (it->argument.empty()) {
        it->argument = session.server;
    }
    if (!session.metadata.empty()) {
        profile.jvmArgs.push_back("-Dauthlibinjector.yggdrasil.prefetched=" + session.metadata);
    }
    job.log(core::Level::Launcher, "Logging in through " + session.server + " with " + it->library.path.filename().string());
    return {};
}

}  // namespace

core::Result<std::unique_ptr<GameSession>> launch(instances::Instance& instance, const LaunchOptions& options, core::Job& job,
                                                  std::function<void(const LogLine&)> onLine)
{
    job.step("launch", "Resolving the components of " + instance.name());
    auto pack = instance.profile();
    if (!pack) {
        return core::fail(pack.error());
    }
    SKINNY_TRY(pack->resolve(job));
    auto profile = pack->launchProfile(job);
    if (!profile) {
        return core::fail(profile.error());
    }
    for (const auto& problem : profile->problems) {
        job.warn(problem);
    }

    job.step("launch", "Downloading game files");
    SKINNY_TRY(meta::downloadGameFiles(*profile, job));
    if (job.cancelled()) {
        return core::fail("Cancelled.");
    }

    job.step("launch", "Choosing Java");
    auto java = java::forInstance(instance, *profile, job);
    if (!java) {
        return core::fail(java.error());
    }
    job.log(core::Level::Launcher, "Java " + java->version + " (" + java->arch + ", " + java->vendor + ") at " + java->path.string());

    // CreateGameFolders; 'server-resource-packs' works around MCL-3732
    const auto gameDir = instance.gameDir();
    SKINNY_TRY(core::fs::ensureDir(gameDir));
    (void)core::fs::ensureDir(gameDir / "server-resource-packs");

    job.step("launch", "Preparing assets");
    auto assets = meta::prepareAssets(*profile, gameDir, job);
    if (!assets) {
        return core::fail(assets.error());
    }

    job.step("launch", "Extracting natives");
    const auto nativesDir = instance.dir() / "natives";
    SKINNY_TRY(extractNatives(profile->natives, nativesDir, java->major));

    LaunchContext context;
    context.instanceName = instance.name();
    context.instanceId = instance.id();
    context.instanceDir = std::filesystem::absolute(instance.dir());
    context.gameDir = std::filesystem::absolute(gameDir);
    context.nativesDir = std::filesystem::absolute(nativesDir);
    context.assetsDir = *assets;
    context.assetsRoot = std::filesystem::absolute(core::paths::assets());
    context.librariesDir = std::filesystem::absolute(core::paths::libraries());
    context.javaPath = java->path;
    context.javaMajor = java->major;
    context.minMemMiB = intSetting(instance, "MinMemAlloc", 512);
    context.maxMemMiB = intSetting(instance, "MaxMemAlloc", 1024);
    context.permGenMiB = intSetting(instance, "PermGen", 128);
    context.jvmArgs = instance.setting("JvmArgs");
    context.maximized = instance.setting("LaunchMaximized") == "true";
    context.windowWidth = intSetting(instance, "MinecraftWinWidth", 854);
    context.windowHeight = intSetting(instance, "MinecraftWinHeight", 480);
    auto session = player(options, job);
    if (!session) {
        return core::fail(session.error());
    }
    context.playerName = session->name;
    context.uuid = session->uuid;
    context.accessToken = session->accessToken;
    context.userType = session->userType;
    if (!session->server.empty()) {
        SKINNY_TRY(addYggdrasilAgent(*profile, *session, job));
    }

    auto server = options.server;
    if (server.empty() && options.world.empty() && instance.setting("JoinServerOnLaunch") == "true") {
        server = instance.setting("JoinServerOnLaunchAddress");
    }
    if (!server.empty()) {
        std::tie(context.serverAddress, context.serverPort) = parseServerAddress(server);
    } else {
        context.world = options.world;
    }

    if (launcherType(*profile) == "legacy") {
        auto legacy = core::embedded::extract("NewLaunchLegacy.jar");
        if (!legacy) {
            return core::fail(legacy.error());
        }
        context.launcherJars.push_back(*legacy);
    }
    auto newLaunch = core::embedded::extract("NewLaunch.jar");
    if (!newLaunch) {
        return core::fail(newLaunch.error());
    }
    context.launcherJars.push_back(*newLaunch);

    std::string javaArgs;
    for (const auto& arg : javaArguments(*profile, context)) {
        javaArgs += (javaArgs.empty() ? "" : " ") + arg;
    }
    job.log(core::Level::Launcher, "Java arguments:\n  " + javaArgs);

    core::ProcessOptions process;
    process.argv = commandLine(*profile, context);
    process.cwd = gameDir;
    java::cleanEnvironment(process);
    for (auto& [key, value] : launchEnvironment(*profile, context)) {
        process.env[key] = value;
    }
    process.stdinData = launchScript(*profile, context) + "launch\n";

    // one reader thread delivers the lines, so the previous level per stream needs no lock
    auto previous = std::make_shared<std::pair<core::Level, core::Level>>(core::Level::Info, core::Level::Error);
    auto handler = [onLine = std::move(onLine), previous](std::string_view text, bool fromStderr) {
        LogLine line{ .text = std::string(text) };
        auto& last = fromStderr ? previous->second : previous->first;
        line.level = classifyLine(line.text, fromStderr, last);
        last = line.level;
        if (onLine) {
            onLine(line);
        }
    };

    job.step("launch", "Starting Minecraft");
    const auto startMs = nowMs();
    auto started = core::Process::start(std::move(process), std::move(handler));
    if (!started) {
        return core::fail("Couldn't start Minecraft: " + started.error());
    }
    job.log(core::Level::Launcher, "Minecraft process ID: " + std::to_string((*started)->pid()));
    return std::unique_ptr<GameSession>(std::make_unique<ProcessSession>(std::move(*started), instance, startMs));
}

}  // namespace game
