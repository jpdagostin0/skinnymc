// SPDX-License-Identifier: GPL-3.0-only
#include "game/Java.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <map>
#include <optional>
#include <thread>

#include "core/Paths.h"
#include "game/JavaCheck.h"

namespace game::java {

namespace fs = std::filesystem;

namespace {

bool compatible(const Install& install, const std::vector<int>& majors)
{
    return majors.empty() || std::ranges::find(majors, install.major) != majors.end();
}

std::string majorList(const std::vector<int>& majors)
{
    std::string out;
    for (const int major : majors) {
        out += (out.empty() ? "" : ", ") + std::to_string(major);
    }
    return out;
}

/// Prism's VerifyJavaInstall: a Java the instance can't run with fails unless IgnoreJavaCompatibility is set.
core::Result<Install> verify(const instances::Instance& instance, Install install, const meta::LaunchProfile& profile, core::Job& job)
{
    if (!install.is64Bit && std::atoi(instance.setting("MaxMemAlloc").c_str()) > 2048) {
        job.log(core::Level::Error, "The selected Java is 32-bit and doesn't support more than 2048 MiB of memory; the instance may not start.");
    }
    if (compatible(install, profile.compatibleJavaMajors)) {
        return install;
    }
    if (instance.setting("IgnoreJavaCompatibility") == "true") {
        job.warn("Java " + std::to_string(install.major) + " isn't compatible with this instance. Things might break.");
        return install;
    }
    return core::fail("This instance isn't compatible with Java " + std::to_string(install.major) + "; it needs Java " +
                      majorList(profile.compatibleJavaMajors) +
                      ". Change the Java in the instance's settings, or turn off the Java compatibility check.");
}

/// Like Prism's AutoInstallJava::setJavaPath: the automatic choice becomes the instance's Java.
Install remember(instances::Instance& instance, Install install, core::Job& job)
{
    instance.setOverride("JavaPath", install.path.string());
    auto& config = instance.config();
    config.setBool("AutomaticJava", true);
    config.set("JavaVersion", install.version);
    config.set("JavaArchitecture", install.is64Bit ? "64" : "32");
    config.set("JavaRealArchitecture", install.arch);
    config.set("JavaVendor", install.vendor);
    job.log(core::Level::Launcher, "Compatible Java found at: " + install.path.string() + ".");
    return install;
}

core::Result<Install> configured(const instances::Instance& instance)
{
    const auto setting = instance.setting("JavaPath");
    return check(setting.empty() ? fs::path("java") : fs::path(setting));
}

}  // namespace

std::vector<Install> findAll(core::Job& job)
{
    const auto paths = candidates();
    std::vector<std::optional<Install>> results(paths.size());
    std::atomic<std::size_t> next = 0;
    std::atomic<std::size_t> done = 0;
    job.step("java", "Checking Java installations");
    {
        std::vector<std::jthread> workers;
        const auto threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
        const auto count = std::min<std::size_t>(paths.size(), threads);
        for (std::size_t i = 0; i < count; ++i) {
            workers.emplace_back([&] {
                for (auto index = next++; index < paths.size() && !job.cancelled(); index = next++) {
                    std::error_code error;
                    if (fs::exists(paths[index], error)) {
                        if (auto install = check(paths[index])) {
                            results[index] = std::move(*install);
                        }
                    }
                    job.progress(static_cast<std::int64_t>(++done), static_cast<std::int64_t>(paths.size()));
                }
            });
        }
    }

    // the same Java is often reachable through several paths (PATH symlinks, jre/ inside a JDK)
    std::vector<Install> out;
    std::map<fs::path, std::size_t> seen;
    for (auto& result : results) {
        if (!result) {
            continue;
        }
        std::error_code error;
        auto real = fs::canonical(result->path, error);
        if (error) {
            real = result->path;
        }
        if (seen.emplace(real, out.size()).second) {
            out.push_back(std::move(*result));
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Install& a, const Install& b) { return a.major > b.major; });
    return out;
}

core::Result<Install> forInstance(instances::Instance& instance, const meta::LaunchProfile& profile, core::Job& job)
{
    const bool autoSwitch = instance.setting("AutomaticJavaSwitch") == "true";
    const bool autoDownload = instance.setting("AutomaticJavaDownload") == "true";
    const bool alreadyHasJava =
        instance.config().getBool("OverrideJavaLocation") && !resolveExecutable(instance.setting("JavaPath")).empty();
    if (!autoSwitch || alreadyHasJava) {
        auto install = configured(instance);
        if (!install) {
            return core::fail(install.error());
        }
        return verify(instance, std::move(*install), profile, job);
    }

    const auto& majors = profile.compatibleJavaMajors;
    if (!majors.empty()) {
        for (auto& install : findAll(job)) {
            if (compatible(install, majors)) {
                if (!install.is64Bit) {
                    job.log(core::Level::Launcher, "The automatic Java mechanism picked a 32-bit Java.");
                }
                return remember(instance, std::move(install), job);
            }
        }
    }
    if (autoDownload && !majors.empty()) {
        if (!profile.compatibleJavaName.empty()) {
            const auto partial = core::paths::java() / profile.compatibleJavaName / "bin" / "java";
            std::error_code error;
            if (fs::exists(partial, error)) {
                if (auto install = check(partial); install && compatible(*install, majors)) {
                    return remember(instance, std::move(*install), job);
                }
            }
        }
        for (const int major : majors) {
            auto install = download(major, profile.compatibleJavaName, job);
            if (install) {
                return remember(instance, std::move(*install), job);
            }
            job.warn(install.error());
        }
        // Mojang has no runtime for every system; Adoptium's builds are the fallback
        if (!profile.compatibleJavaName.empty()) {
            for (const int major : majors) {
                auto install = download(major, "", job);
                if (install) {
                    return remember(instance, std::move(*install), job);
                }
                job.warn(install.error());
            }
        }
    }

    job.warn("No compatible Java was found. Using the default one.");
    auto install = configured(instance);
    if (!install) {
        return core::fail("No Java " + majorList(majors) + " was found. " + install.error());
    }
    return verify(instance, std::move(*install), profile, job);
}

}  // namespace game::java
