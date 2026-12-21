// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <set>
#include <sstream>

#include "core/Paths.h"
#include "game/Java.h"
#include "game/JavaCheck.h"

namespace game::java {

namespace fs = std::filesystem;

namespace {

std::string environment(const char* name, const std::string& fallback = {})
{
    const char* value = std::getenv(name);
    return value && *value ? std::string(value) : fallback;
}

std::vector<fs::path> subdirectories(const fs::path& dir)
{
    std::vector<fs::path> out;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(dir, error)) {
        if (entry.is_directory(error)) {
            out.push_back(entry.path());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

class Collector {
   public:
    void add(const fs::path& path)
    {
        if (!path.empty() && m_seen.insert(path).second) {
            m_paths.push_back(path);
        }
    }

    /// Prism's scanJavaDir: <entry>/jre/bin/java and <entry>/bin/java for every directory entry passing \a filter.
    void scanJavaDir(const fs::path& dir, const std::function<bool(const std::string&)>& filter = {})
    {
        for (const auto& entry : subdirectories(dir)) {
            if (filter && !filter(entry.filename().string())) {
                continue;
            }
            std::error_code error;
            const auto prefix = fs::canonical(entry, error);
            add((error ? entry : prefix) / "jre" / "bin" / "java");
            add((error ? entry : prefix) / "bin" / "java");
        }
    }

    /// Also under $SNAP, where snaps see the standard directories.
    void scanJavaDirs(const fs::path& dir)
    {
        scanJavaDir(dir);
        if (const auto snap = environment("SNAP"); !snap.empty()) {
            scanJavaDir(fs::path(snap + dir.string()));
        }
    }

    std::vector<fs::path> take() { return std::move(m_paths); }

   private:
    std::set<fs::path> m_seen;
    std::vector<fs::path> m_paths;
};

/// Runtimes of the official launcher: the first "bin" directory found below ~/.minecraft/runtime's subdirectories.
void minecraftBundle(Collector& out, const fs::path& home)
{
#if defined(__APPLE__)
    std::vector<fs::path> pending{ home / "Library" / "Application Support" / "minecraft" / "runtime" };
#else
    std::vector<fs::path> pending{ home / ".minecraft" / "runtime" };
#endif
    while (!pending.empty()) {
        const auto dir = pending.front();
        pending.erase(pending.begin());
        const auto entries = subdirectories(dir);
        bool binFound = false;
        for (const auto& entry : entries) {
            if (entry.filename() == "bin") {
                out.add(entry / "java");
                binFound = true;
                break;
            }
        }
        if (!binFound) {
            pending.insert(pending.end(), entries.begin(), entries.end());
        }
    }
}

/// Runtimes downloaded into <data>/java/: <name>/jre/bin/java, <name>/bin/java, <name>/java.
void downloadedRuntimes(Collector& out)
{
    for (const auto& entry : subdirectories(core::paths::java())) {
        out.add(entry / "jre" / "bin" / "java");
        out.add(entry / "bin" / "java");
        out.add(entry / "java");
    }
}

/// JAVA_HOME and the PATH entries that contain a java, like Prism's addJavasFromEnv.
void fromEnvironment(Collector& out)
{
    // packagers list their JDKs' java executables here (the Nix package does), ':'-separated
    std::istringstream packaged(environment("SKINNYMC_JAVA_PATHS"));
    for (std::string java; std::getline(packaged, java, ':');) {
        if (!java.empty()) {
            out.add(java);
        }
    }
    if (const auto home = environment("JAVA_HOME"); !home.empty()) {
        out.add(fs::path(home) / "bin" / "java");
    }
    std::istringstream dirs(environment("PATH"));
    for (std::string dir; std::getline(dirs, dir, ':');) {
        std::error_code error;
        const auto java = fs::path(dir) / "java";
        if (!dir.empty() && fs::exists(java, error)) {
            out.add(java);
        }
    }
}

}  // namespace

std::vector<fs::path> candidates()
{
    Collector out;
    if (const auto java = resolveExecutable("java"); !java.empty()) {
        out.add(java);
    }
    const fs::path home = environment("HOME", "/");

#if defined(__APPLE__)
    out.add("/Applications/Xcode.app/Contents/Applications/Application Loader.app/Contents/MacOS/itms/java/bin/java");
    out.add("/Library/Internet Plug-Ins/JavaAppletPlugin.plugin/Contents/Home/bin/java");
    out.add("/System/Library/Frameworks/JavaVM.framework/Versions/Current/Commands/java");
    for (const fs::path& root : { fs::path("/Library/Java/JavaVirtualMachines"), home / "Library/Java/JavaVirtualMachines" }) {
        for (const auto& jvm : subdirectories(root)) {
            out.add(jvm / "Contents/Home/bin/java");
            out.add(jvm / "Contents/Home/jre/bin/java");
            out.add(jvm / "Contents/Commands/java");
        }
    }
    for (const auto& jvm : subdirectories("/System/Library/Java/JavaVirtualMachines")) {
        out.add(jvm / "Contents/Home/bin/java");
        out.add(jvm / "Contents/Commands/java");
    }
#elif defined(__linux__)
    out.scanJavaDirs("/usr/java");
    out.scanJavaDirs("/usr/lib/jvm");
    out.scanJavaDirs("/usr/lib64/jvm");
    out.scanJavaDirs("/usr/lib32/jvm");
    // Gentoo's openjdk / openjdk-bin and AOSC OS's openjdk locations
    const auto gentoo = [](const std::string& name) { return name.starts_with("openjdk-") || name.starts_with("openj9-"); };
    const auto aosc = [](const std::string& name) { return name == "java" || name.starts_with("java-"); };
    out.scanJavaDir("/usr/lib64", gentoo);
    out.scanJavaDir("/usr/lib", gentoo);
    out.scanJavaDir("/opt", gentoo);
    out.scanJavaDir("/usr/lib", aosc);
    out.scanJavaDirs("/opt/jdk");
    out.scanJavaDirs("/opt/jdks");
    out.scanJavaDirs("/opt/ibm");
    out.scanJavaDirs("/app/jdk");
#elif defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    // ports install to /usr/local
    out.scanJavaDirs("/usr/local");
#endif

    // IntelliJ, sdkman, asdf and Gradle toolchain downloads
    out.scanJavaDirs(home / ".jdks");
    out.scanJavaDirs(fs::path(environment("SDKMAN_DIR", (home / ".sdkman").string())) / "candidates" / "java");
    out.scanJavaDirs(fs::path(environment("ASDF_DATA_DIR", (home / ".asdf").string())) / "installs" / "java");
    out.scanJavaDirs(fs::path(environment("GRADLE_USER_HOME", (home / ".gradle").string())) / "jdks");

    minecraftBundle(out, home);
    downloadedRuntimes(out);
    // Prism Launcher's own downloads, when it is installed next to us
    const fs::path dataHome = environment("XDG_DATA_HOME", (home / ".local/share").string());
    for (const auto& prismJava : { dataHome / "PrismLauncher/java", home / ".var/app/org.prismlauncher.PrismLauncher/data/PrismLauncher/java" }) {
        for (const auto& entry : subdirectories(prismJava)) {
            out.add(entry / "jre" / "bin" / "java");
            out.add(entry / "bin" / "java");
        }
    }
    fromEnvironment(out);
    return out.take();
}

}  // namespace game::java
