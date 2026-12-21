// SPDX-License-Identifier: GPL-3.0-only
#include "game/JavaDownload.h"

#include <algorithm>

#include "core/Config.h"
#include "core/Fs.h"
#include "core/Hash.h"
#include "core/Paths.h"
#include "core/Platform.h"
#include "core/Zip.h"
#include "game/Java.h"
#include "meta/Meta.h"

namespace game::java {

namespace fs = std::filesystem;

namespace {

core::Status installManifest(const Runtime& runtime, const fs::path& target, core::Job& job)
{
    job.step("java", "Downloading the Java " + std::to_string(runtime.major) + " file list");
    auto body = net::get(runtime.url, {}, &job);
    if (!body) {
        return core::fail(body.error());
    }
    if (runtime.checksumType == "sha1" && !runtime.checksumHash.empty() && core::hash::sha1(*body) != runtime.checksumHash) {
        return core::fail("The Java " + std::to_string(runtime.major) + " file list doesn't match its checksum.");
    }
    auto manifest = core::parseJson(*body, "the Java file list");
    if (!manifest) {
        return core::fail(manifest.error());
    }
    auto plan = planManifest(*manifest, target);
    if (!plan) {
        return core::fail(plan.error());
    }
    for (const auto& dir : plan->directories) {
        SKINNY_TRY(core::fs::ensureDir(dir));
    }
    SKINNY_TRY(net::downloadAll(std::move(plan->downloads), job, "Java files"));
    for (const auto& file : plan->executables) {
        std::error_code error;
        fs::permissions(file, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, error);
        if (error) {
            return core::fail("Couldn't make " + file.string() + " executable: " + error.message() + ".");
        }
    }
    for (const auto& [link, linkTarget] : plan->links) {
        std::error_code error;
        if (fs::is_symlink(fs::symlink_status(link, error))) {
            fs::remove(link, error);
        }
        fs::create_symlink(linkTarget, link, error);
        if (error) {
            return core::fail("Couldn't create the link " + link.string() + ": " + error.message() + ".");
        }
    }
    return {};
}

core::Status installArchive(const Runtime& runtime, const fs::path& target, core::Job& job)
{
    const auto fileName = runtime.url.substr(runtime.url.find_last_of('/') + 1);
    const bool zip = fileName.ends_with(".zip");
    if (!zip) {
        // Adoptium's Linux and macOS builds are .tar.gz; unpacking them needs a tar reader this program doesn't have
        return core::fail("Java " + std::to_string(runtime.major) + " for " + runtime.runtimeOS +
                          " only comes as a .tar.gz archive, which can't be unpacked yet. Install Java " + std::to_string(runtime.major) +
                          " yourself and set its path in the instance's settings.");
    }
    const auto archive = core::paths::cache() / "java-downloads" / core::fs::sanitizeName(fileName);
    net::Download download{ .url = runtime.url, .target = archive };
    if (runtime.checksumType == "sha256") {
        download.sha256 = runtime.checksumHash;
    } else if (runtime.checksumType == "sha1") {
        download.sha1 = runtime.checksumHash;
    }
    SKINNY_TRY(net::downloadAll({ download }, job, "Java archives"));

    job.step("java", "Extracting Java " + std::to_string(runtime.major));
    auto entries = core::zip::list(archive);
    if (!entries) {
        return core::fail(entries.error());
    }
    if (entries->empty()) {
        return core::fail("The Java " + std::to_string(runtime.major) + " archive is empty.");
    }
    // like Prism: everything below the first entry's top-level folder lands directly in the target
    const auto& first = entries->front().name;
    const auto prefix = first.substr(0, first.find('/') + 1);
    auto status = core::zip::extract(archive, target, [&prefix](const std::string& entry) -> std::string {
        if (prefix.empty() || !entry.starts_with(prefix)) {
            return prefix.empty() ? entry : std::string();
        }
        return entry.substr(prefix.size());
    });
    std::error_code error;
    fs::remove(archive, error);
    return status;
}

}  // namespace

std::string runtimeOS()
{
    const auto os = core::platform::osName();
    const auto arch = core::platform::archName();
    std::string archPart = arch;
    if (arch == "x86_64") {
        archPart = "x64";
    } else if (arch == "x86") {
        archPart = "x86";
    }
    if (os == "linux") {
        return "linux-" + archPart;
    }
    if (os == "osx") {
        return "mac-os-" + archPart;
    }
    if (os == "windows") {
        return "windows-" + archPart;
    }
    return {};
}

std::vector<Runtime> parseRuntimes(const core::Json& versionFile)
{
    std::vector<Runtime> out;
    const auto it = versionFile.is_object() ? versionFile.find("runtimes") : versionFile.end();
    if (it == versionFile.end() || !it->is_array()) {
        return out;
    }
    for (const auto& entry : *it) {
        Runtime runtime;
        runtime.name = core::value<std::string>(entry, "name");
        runtime.vendor = core::value<std::string>(entry, "vendor");
        runtime.url = core::value<std::string>(entry, "url");
        runtime.downloadType = core::value<std::string>(entry, "downloadType");
        runtime.packageType = core::value<std::string>(entry, "packageType");
        runtime.runtimeOS = core::value<std::string>(entry, "runtimeOS", "unknown");
        const auto checksum = core::value<core::Json>(entry, "checksum", core::Json::object());
        runtime.checksumType = core::value<std::string>(checksum, "type");
        runtime.checksumHash = core::value<std::string>(checksum, "hash");
        const auto version = core::value<core::Json>(entry, "version", core::Json::object());
        runtime.version = core::value<std::string>(version, "name");
        runtime.major = core::value<int>(version, "major");
        if (!runtime.url.empty()) {
            out.push_back(std::move(runtime));
        }
    }
    return out;
}

core::Result<ManifestPlan> planManifest(const core::Json& manifest, const fs::path& target)
{
    const auto files = core::value<core::Json>(manifest, "files", core::Json());
    if (!files.is_object()) {
        return core::fail("The Java file list has no files.");
    }
    ManifestPlan plan;
    plan.directories.push_back(target);
    for (const auto& [name, entry] : files.items()) {
        // names come from the server: refuse anything that would leave the target
        const fs::path relative = fs::path(name).lexically_normal();
        if (relative.is_absolute() || relative.empty() || *relative.begin() == "..") {
            return core::fail("The Java file list contains an invalid path: " + name + ".");
        }
        const auto path = target / relative;
        const auto type = core::value<std::string>(entry, "type");
        if (type == "directory") {
            plan.directories.push_back(path);
        } else if (type == "link") {
            if (const auto linkTarget = core::value<std::string>(entry, "target"); !linkTarget.empty()) {
                plan.links.emplace_back(path, linkTarget);
            }
        } else if (type == "file") {
            const auto raw = core::value<core::Json>(core::value<core::Json>(entry, "downloads", core::Json::object()), "raw",
                                                     core::Json::object());
            const auto url = core::value<std::string>(raw, "url");
            if (url.empty()) {
                continue;
            }
            plan.downloads.push_back(net::Download{
                .url = url, .target = path, .sha1 = core::value<std::string>(raw, "sha1"), .size = core::value<std::int64_t>(raw, "size", -1) });
            if (core::value<bool>(entry, "executable")) {
                plan.executables.push_back(path);
            }
        }
    }
    return plan;
}

core::Result<Install> installRuntime(const Runtime& runtime, core::Job& job)
{
    const auto major = runtime.major;
    const auto target = core::paths::java() / core::fs::sanitizeName(runtime.name.empty() ? "java" + std::to_string(major) : runtime.name);

    core::Status installed;
    if (runtime.downloadType == "manifest") {
        installed = installManifest(runtime, target, job);
    } else if (runtime.downloadType == "archive") {
        installed = installArchive(runtime, target, job);
    } else {
        installed = core::fail("Couldn't determine how to download Java " + std::to_string(major) + ".");
    }
    if (!installed) {
        (void)core::fs::removeAll(target);
        return core::fail(installed.error());
    }

    // Prism remembers what it installed per runtime so it can tell when an update is available
    auto& config = core::globalConfig();
    auto hashes = core::parseJson(config.getString("AutomaticJavaHashes"), "AutomaticJavaHashes");
    core::Json map = hashes && hashes->is_object() ? *hashes : core::Json::object();
    map[runtime.name] = runtime.checksumHash;
    config.set("AutomaticJavaHashes", map.dump());

    for (const auto& java : { target / "bin" / "java", target / "jre" / "bin" / "java", target / "Contents" / "Home" / "bin" / "java" }) {
        std::error_code error;
        if (fs::exists(java, error)) {
            return check(java);
        }
    }
    return core::fail("The downloaded Java " + std::to_string(major) + " has no java executable.");
}

core::Result<Install> download(int major, const std::string& runtimeName, core::Job& job)
{
    const auto system = runtimeOS();
    if (system.empty()) {
        return core::fail("Java can't be downloaded automatically for this system.");
    }
    const std::string uid = runtimeName.empty() ? "net.adoptium.java" : "net.minecraft.java";
    const auto versionName = "java" + std::to_string(major);
    job.step("java", "Looking up Java " + std::to_string(major));
    auto file = meta::versionFile(uid, versionName, job);
    if (!file) {
        return core::fail("Couldn't find Java " + std::to_string(major) + " to download: " + file.error());
    }
    auto runtimes = parseRuntimes(*file);
    std::erase_if(runtimes, [&](const Runtime& runtime) {
        return runtime.runtimeOS != system || (!runtimeName.empty() && runtime.name != runtimeName);
    });
    // a JRE is enough to play, so prefer it over a JDK
    std::stable_sort(runtimes.begin(), runtimes.end(),
                     [](const Runtime& a, const Runtime& b) { return (a.packageType == "jre") > (b.packageType == "jre"); });
    if (runtimes.empty()) {
        return core::fail("There is no Java " + std::to_string(major) + " download for " + system + ".");
    }
    return installRuntime(runtimes.front(), job);
}

}  // namespace game::java
