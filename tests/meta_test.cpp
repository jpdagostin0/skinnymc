// SPDX-License-Identifier: GPL-3.0-only
#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <unistd.h>

#include "core/Fs.h"
#include "core/Json.h"
#include "core/Paths.h"
#include "core/Platform.h"
#include "meta/GradleSpecifier.h"
#include "meta/Meta.h"
#include "meta/PackProfile.h"
#include "meta/VersionFile.h"

namespace fs = std::filesystem;

namespace {

const fs::path realData = "/home/jp/.cache/slimtest-create";

/// Points core::paths at a hard-linked copy of the real data dir (or an empty dir) for one test.
struct ScratchData {
    fs::path previous = core::paths::data();
    fs::path dir;

    explicit ScratchData(const std::string& name, bool copyReal)
    {
        dir = fs::temp_directory_path() / ("skinny-meta-" + name + "-" + std::to_string(::getpid()));
        fs::remove_all(dir);
        if (copyReal) {
            fs::copy(realData, dir, fs::copy_options::recursive | fs::copy_options::create_hard_links);
        }
        REQUIRE(core::paths::init(dir));
    }
    ~ScratchData()
    {
        (void)core::paths::init(previous);
        std::error_code error;
        fs::remove_all(dir, error);
    }
    ScratchData(const ScratchData&) = delete;
    ScratchData& operator=(const ScratchData&) = delete;
};

bool hasRealData()
{
    std::error_code error;
    return fs::exists(realData / "instances", error);
}

const meta::Component* find(const meta::PackProfile& profile, const std::string& uid)
{
    const auto& list = profile.components();
    const auto it = std::ranges::find(list, uid, &meta::Component::uid);
    return it == list.end() ? nullptr : &*it;
}

std::vector<std::string> uids(const meta::PackProfile& profile)
{
    std::vector<std::string> out;
    for (const auto& component : profile.components()) {
        out.push_back(component.uid);
    }
    return out;
}

}  // namespace

TEST_CASE("meta: GradleSpecifier like Prism")
{
    const auto spec = meta::GradleSpecifier::parse("org.gradle.test.classifiers:service:1.0:jdk15@jar");
    REQUIRE(spec.valid);
    CHECK(spec.group == "org.gradle.test.classifiers");
    CHECK(spec.classifier == "jdk15");
    CHECK(spec.serialize() == "org.gradle.test.classifiers:service:1.0:jdk15@jar");
    CHECK(spec.toPath() == "org/gradle/test/classifiers/service/1.0/service-1.0-jdk15.jar");
    CHECK(meta::GradleSpecifier::parse("a:b:1@zip").fileName() == "b-1.zip");
    CHECK_FALSE(meta::GradleSpecifier::parse("broken").valid);
    CHECK(spec.matchName(meta::GradleSpecifier::parse("org.gradle.test.classifiers:service:2.0:jdk15")));
}

TEST_CASE("meta: library rules, natives and URLs")
{
    ScratchData data("rules", false);
    const meta::RuntimeContext linux64{ "linux", "x86_64", true };
    const meta::RuntimeContext arm{ "linux", "arm64", true };
    const auto file = meta::parseVersionFile(core::Json::parse(R"({
        "uid": "test", "version": "1",
        "libraries": [
            { "name": "org.lwjgl.lwjgl:lwjgl-platform:2.9.4", "natives": { "linux": "natives-linux-${arch}", "osx": "natives-osx" },
              "extract": { "exclude": ["META-INF/"] },
              "downloads": { "classifiers": { "natives-linux-64": { "url": "https://x/n64.jar", "sha1": "aa", "size": 3 } } } },
            { "name": "only:osx:1", "rules": [ { "action": "allow", "os": { "name": "osx" } } ] },
            { "name": "not:osx:1", "rules": [ { "action": "allow" }, { "action": "disallow", "os": { "name": "osx" } } ] },
            { "name": "maven:lib:2", "url": "https://maven.example/" },
            { "name": "plain:lib:3" },
            { "name": "local:lib:4", "MMC-hint": "local" }
        ] })"),
                                             "test");
    REQUIRE(file);
    const auto& libs = file->libraries;
    REQUIRE(libs.size() == 6);
    CHECK(libs[0].isActive(linux64));
    CHECK_FALSE(libs[0].isActive(arm));  // no "linux-arm64" classifier and arm64 isn't a legacy arch
    const auto native = libs[0].resolve(linux64, "/inst");
    CHECK(native.native);
    CHECK(native.url == "https://x/n64.jar");
    CHECK(native.path == core::paths::libraries() / "org/lwjgl/lwjgl/lwjgl-platform/2.9.4/lwjgl-platform-2.9.4-natives-linux-64.jar");
    CHECK(native.extractExclude == std::vector<std::string>{ "META-INF/" });
    CHECK_FALSE(libs[1].isActive(linux64));
    CHECK(libs[2].isActive(linux64));
    CHECK_FALSE(libs[2].isActive({ "osx", "x86_64", true }));
    CHECK(libs[3].resolve(linux64, "/inst").url == "https://maven.example/maven/lib/2/lib-2.jar");
    CHECK(libs[4].resolve(linux64, "/inst").url == "https://libraries.minecraft.net/plain/lib/3/lib-3.jar");
    const auto local = libs[5].resolve(linux64, "/inst");
    CHECK(local.url.empty());
    CHECK(local.path == fs::path("/inst/libraries/lib-4.jar"));

    meta::LaunchProfile profile;
    meta::applyVersionFile(*file, profile, linux64, "/inst");
    CHECK(profile.natives.size() == 1);
    CHECK(profile.libraries.size() == 4);
    // a later component with a higher version replaces the library in place; a lower one doesn't
    const auto newer = meta::parseVersionFile(core::Json::parse(R"({"uid":"b","libraries":[{"name":"plain:lib:4"},{"name":"maven:lib:1"}]})"), "b");
    REQUIRE(newer);
    meta::applyVersionFile(*newer, profile, linux64, "/inst");
    CHECK(profile.libraries.size() == 4);
    CHECK(profile.libraries[2].name == "plain:lib:4");
    CHECK(profile.libraries[1].name == "maven:lib:2");
}

TEST_CASE("meta: mmc-pack.json round trip keeps unknown members")
{
    ScratchData data("pack", false);
    const auto dir = core::paths::data() / "inst";
    const auto text = R"({"components":[{"cachedName":"Minecraft","cachedRequires":[{"suggests":"3.3.3","uid":"org.lwjgl3"}],
        "cachedVersion":"1.21.4","important":true,"uid":"net.minecraft","version":"1.21.4","futureKey":{"a":1}}],
        "formatVersion":1,"other":"x"})";
    REQUIRE(core::fs::writeAtomic(dir / "mmc-pack.json", text));
    auto profile = meta::PackProfile::load(dir);
    REQUIRE(profile);
    CHECK(profile->minecraftVersion() == "1.21.4");
    REQUIRE(profile->save());
    CHECK(*core::readJson(dir / "mmc-pack.json") == core::Json::parse(text));

    profile->setComponent("net.fabricmc.fabric-loader", "0.16.0");
    CHECK(profile->loaders() == std::vector<std::string>{ "fabric" });
    profile->removeComponent("net.fabricmc.fabric-loader");
    profile->setComponent("org.quiltmc.quilt-loader", "0.26.0");
    CHECK(profile->loaders() == std::vector<std::string>{ "quilt", "fabric" });
}

TEST_CASE("meta: version lists and loader picks [net]")
{
    ScratchData data("versions", false);
    core::Job job;
    auto minecraft = meta::versions("net.minecraft", job);
    REQUIRE(minecraft);
    const auto it = std::ranges::find(*minecraft, std::string("1.21.4"), &meta::VersionEntry::version);
    REQUIRE(it != minecraft->end());
    CHECK(it->type == "release");
    CHECK_FALSE(it->sha256.empty());
    CHECK(minecraft->front().releaseTime >= it->releaseTime);  // newest first

    auto fabric = meta::pickLoaderVersion("net.fabricmc.fabric-loader", "1.21.4", job);
    REQUIRE(fabric);
    CHECK_FALSE(fabric->empty());
    auto forge = meta::pickLoaderVersion("net.minecraftforge", "1.19.2", job);
    REQUIRE(forge);
    CHECK(forge->starts_with("43."));
    CHECK_FALSE(meta::pickLoaderVersion("net.minecraftforge", "0.0-none", job));

    auto file = meta::versionFile("net.minecraft", "1.21.4", job);
    REQUIRE(file);
    CHECK(fs::exists(core::paths::meta() / "net.minecraft" / "1.21.4.json"));
    auto packages = meta::packages(job);
    REQUIRE(packages);
    CHECK(std::ranges::contains(*packages, std::string("net.minecraft"), &meta::Package::uid));
}

TEST_CASE("meta: real instances resolve, launch profile and game files [net]")
{
    if (!hasRealData()) {
        return;
    }
    ScratchData data("real", true);
    core::Job job;
    struct Expect {
        std::string instance, mainClass, assets, lwjgl;
        int java;
    };
    for (const auto& expect : { Expect{ "1.21.4 Fabric", "net.fabricmc.loader.impl.launch.knot.KnotClient", "19", "3.3.3", 21 },
                                Expect{ "1.19.2 Forge", "io.github.zekerzhayard.forgewrapper.installer.Main", "1.19", "3.3.1", 17 } }) {
        CAPTURE(expect.instance);
        const auto dir = core::paths::instances() / expect.instance;
        auto profile = meta::PackProfile::load(dir);
        REQUIRE(profile);
        const auto before = uids(*profile);
        auto resolved = profile->resolve(job);
        REQUIRE_MESSAGE(resolved, (resolved ? "" : resolved.error()));
        CHECK(uids(*profile) == before);
        CHECK(profile->version("org.lwjgl3") == expect.lwjgl);

        auto launch = profile->launchProfile(job);
        REQUIRE_MESSAGE(launch, (launch ? "" : launch.error()));
        CHECK(launch->mainClass == expect.mainClass);
        CHECK(launch->assets.id == expect.assets);
        CHECK(std::ranges::contains(launch->compatibleJavaMajors, expect.java));
        CHECK(launch->minecraftVersion == profile->minecraftVersion());
        CHECK(launch->natives.empty());  // LWJGL 3 natives are plain classpath jars
        const auto classpath = launch->classpath();
        CHECK(classpath.back() == launch->mainJar.path);
        if (core::platform::osName() == "linux" && core::platform::archName() == "x86_64") {
            CHECK(std::ranges::any_of(classpath, [&](const fs::path& p) { return p.filename() == "lwjgl-natives-linux-" + expect.lwjgl + ".jar"; }));
            CHECK_FALSE(std::ranges::any_of(classpath, [](const fs::path& p) { return p.string().find("macos") != std::string::npos; }));
        }

        REQUIRE(meta::downloadGameFiles(*launch, job));
        for (const auto& path : classpath) {
            CAPTURE(path);
            CHECK(fs::exists(path));
        }
        auto assets = meta::prepareAssets(*launch, dir / "minecraft", job);
        REQUIRE(assets);
    }
}

TEST_CASE("meta: fresh profiles get their dependencies [net]")
{
    ScratchData data("fresh", false);
    core::Job job;
    const auto base = core::paths::data();

    auto fabric = *meta::PackProfile::load(base / "fabric");
    fabric.setComponent("net.minecraft", "1.20.4");
    fabric.setComponent("net.fabricmc.fabric-loader", *meta::pickLoaderVersion("net.fabricmc.fabric-loader", "1.20.4", job));
    auto status = fabric.resolve(job);
    REQUIRE_MESSAGE(status, (status ? "" : status.error()));
    CHECK(uids(fabric) == std::vector<std::string>{ "org.lwjgl3", "net.minecraft", "net.fabricmc.intermediary", "net.fabricmc.fabric-loader" });
    CHECK(fabric.version("net.fabricmc.intermediary") == "1.20.4");
    CHECK(fabric.version("org.lwjgl3") == "3.3.2");
    CHECK(find(fabric, "org.lwjgl3")->dependencyOnly);
    CHECK(find(fabric, "net.minecraft")->important);
    CHECK(fs::exists(base / "fabric" / "mmc-pack.json"));

    // changing Minecraft drags intermediary and LWJGL along (Prism's important-changed update)
    fabric.setComponent("net.minecraft", "1.21.4");
    status = fabric.resolve(job);
    REQUIRE_MESSAGE(status, (status ? "" : status.error()));
    CHECK(fabric.version("net.fabricmc.intermediary") == "1.21.4");
    CHECK(fabric.version("org.lwjgl3") == "3.3.3");

    auto forge = *meta::PackProfile::load(base / "forge");
    forge.setComponent("net.minecraft", "1.12.2");
    forge.setComponent("net.minecraftforge", *meta::pickLoaderVersion("net.minecraftforge", "1.12.2", job));
    status = forge.resolve(job);
    REQUIRE_MESSAGE(status, (status ? "" : status.error()));
    CHECK(uids(forge) == std::vector<std::string>{ "org.lwjgl", "net.minecraft", "net.minecraftforge" });
    CHECK(forge.version("org.lwjgl") == "2.9.4-nightly-20150209");
    auto forgeLaunch = forge.launchProfile(job);
    REQUIRE_MESSAGE(forgeLaunch, (forgeLaunch ? "" : forgeLaunch.error()));
    CHECK(forgeLaunch->mainClass == "net.minecraft.launchwrapper.Launch");
    CHECK(std::ranges::contains(forgeLaunch->tweakers, std::string("net.minecraftforge.fml.common.launcher.FMLTweaker")));
    if (core::platform::osName() == "linux" && core::platform::archName() == "x86_64") {
        CHECK_FALSE(forgeLaunch->natives.empty());
        for (const auto& native : forgeLaunch->natives) {
            CHECK(native.path.filename().string().find("natives-linux") != std::string::npos);
            CHECK_FALSE(native.url.empty());
        }
    }

    auto vanilla = *meta::PackProfile::load(base / "vanilla");
    vanilla.setComponent("net.minecraft", "1.7.10");
    status = vanilla.resolve(job);
    REQUIRE_MESSAGE(status, (status ? "" : status.error()));
    CHECK(uids(vanilla) == std::vector<std::string>{ "org.lwjgl", "net.minecraft" });
    CHECK(vanilla.version("org.lwjgl") == "2.9.4-nightly-20150209");  // what 1.7.10 suggests
    auto vanillaLaunch = vanilla.launchProfile(job);
    REQUIRE(vanillaLaunch);
    CHECK(vanillaLaunch->assets.id == "1.7.10");
    CHECK(vanillaLaunch->mainClass == "net.minecraft.client.main.Main");

    // conflicting loaders are reported, not silently resolved
    vanilla.setComponent("net.minecraftforge", *meta::pickLoaderVersion("net.minecraftforge", "1.7.10", job));
    vanilla.setComponent("com.mumfrey.liteloader", *meta::pickLoaderVersion("com.mumfrey.liteloader", "1.7.10", job));
    vanilla.setComponent("net.fabricmc.fabric-loader", "0.16.0");
    CHECK_FALSE(vanilla.resolve(job));
}
