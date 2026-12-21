// SPDX-License-Identifier: GPL-3.0-only
#include <doctest/doctest.h>

#include <filesystem>
#include <map>

#include "content/Import.h"
#include "content/import/Detect.h"
#include "content/import/Planners.h"
#include "core/Fs.h"
#include "core/Hash.h"
#include "core/Paths.h"
#include "core/Zip.h"
#include "net/Http.h"

namespace {

namespace fs = std::filesystem;
using content::imports::PackType;
using content::imports::Plan;

const fs::path g_data = fs::path(SKINNY_TESTDATA) / "import";

core::Result<std::string> readLocal(const std::string& location)
{
    return core::fs::readText(location);
}

const content::imports::PlannedFile* findFile(const Plan& plan, const std::string& path)
{
    const auto it = std::ranges::find(plan.files, path, &content::imports::PlannedFile::path);
    return it == plan.files.end() ? nullptr : &*it;
}

fs::path scratch(const std::string& name)
{
    const auto dir = core::paths::cache() / "import-test" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

}  // namespace

TEST_CASE("Import detects the pack type like Prism")
{
    using content::imports::detect;
    auto cf = detect(*core::zip::list(g_data / "curseforge-pack.zip"));
    REQUIRE(cf);
    CHECK(cf->type == PackType::CurseForge);

    auto prism = detect(*core::zip::list(g_data / "prism-instance.zip"));
    REQUIRE(prism);
    CHECK(prism->type == PackType::Prism);
    CHECK(prism->root == "Zipped Instance/");

    auto legacy = detect(*core::zip::list(g_data / "multimc-legacy.zip"));
    REQUIRE(legacy);
    CHECK(legacy->type == PackType::Prism);
    CHECK(legacy->root == "");

    // a manifest.json below the top level (inside overrides) doesn't make it a CurseForge pack
    CHECK_FALSE(detect({ { "overrides/manifest.json", 1 }, { "readme.txt", 1 } }));
    auto mr = detect({ { "overrides/instance.cfg", 1 }, { "modrinth.index.json", 1 } });
    REQUIRE(mr);
    CHECK(mr->type == PackType::Prism);  // the first match in archive order wins
    CHECK(detect({ { "modrinth.index.json", 1 }, { "overrides/instance.cfg", 1 } })->type == PackType::Modrinth);
}

TEST_CASE("Import plans a CurseForge modpack")
{
    auto manifest = core::zip::read(g_data / "curseforge-pack.zip", "manifest.json");
    REQUIRE(manifest);
    auto plan = content::imports::planCurseForge(*manifest);
    REQUIRE(plan);
    CHECK(plan->type == PackType::CurseForge);
    CHECK(plan->name == "Handmade Pack");
    CHECK(plan->version == "1.2.3");
    REQUIRE(plan->components.size() == 2);
    CHECK(plan->components[0] == std::pair<std::string, std::string>("net.minecraft", "1.20.1"));
    CHECK(plan->components[1] == std::pair<std::string, std::string>("net.minecraftforge", "47.2.0"));
    CHECK(plan->overrides == std::vector<std::string>{ "overrides" });
    CHECK(plan->indexFolder == "flame");
    REQUIRE(plan->curseFiles.size() == 2);  // the duplicate file id is dropped
    CHECK(plan->curseFiles[0].projectId == "238222");
    CHECK(plan->curseFiles[0].fileId == "4712866");
    CHECK(plan->curseFiles[1].required == false);

    content::FileVersion jei;
    jei.id = "4712866";
    jei.projectId = "238222";
    jei.fileName = "jei-1.20.1-forge-15.2.0.27.jar";
    jei.url = "https://edge.forgecdn.net/files/4712/866/jei-1.20.1-forge-15.2.0.27.jar";
    jei.sha1 = "aaaa";
    content::FileVersion pack;
    pack.id = "4567890";
    pack.projectId = "60089";
    pack.fileName = "Blocked Pack.zip";
    pack.sha1 = core::hash::sha1("blocked pack bytes");
    const std::map<std::string, content::imports::CurseProject> projects = {
        { "238222", { 6, "https://www.curseforge.com/minecraft/mc-mods/jei" } },
        { "60089", { 12, "https://www.curseforge.com/minecraft/texture-packs/blocked" } },
    };
    REQUIRE(content::imports::resolveCurseFiles(*plan, { pack, jei }, projects));
    CHECK(plan->curseFiles.empty());
    REQUIRE(plan->files.size() == 2);
    const auto* mod = findFile(*plan, "mods/jei-1.20.1-forge-15.2.0.27.jar");
    REQUIRE(mod);
    CHECK(mod->urls == std::vector<std::string>{ jei.url });
    CHECK(mod->sha1 == "aaaa");
    const auto* blocked = findFile(*plan, "resourcepacks/Blocked Pack.zip");
    REQUIRE(blocked);
    CHECK(blocked->urls.empty());
    CHECK(blocked->websiteUrl == "https://www.curseforge.com/minecraft/texture-packs/blocked/download/4567890");

    // a blocked file is looked for in the download folders, by name and sha1
    const auto empty = scratch("downloads-empty");
    auto missing = content::imports::locateBlockedFiles(*plan, { empty });
    REQUIRE_FALSE(missing);
    CHECK(missing.error().find("Blocked Pack.zip") != std::string::npos);
    CHECK(missing.error().find(blocked->websiteUrl) != std::string::npos);
    CHECK(missing.error().find("jei") == std::string::npos);

    const auto wrong = scratch("downloads-wrong");
    REQUIRE(core::fs::writeAtomic(wrong / "Blocked Pack.zip", "other bytes"));
    CHECK_FALSE(content::imports::locateBlockedFiles(*plan, { wrong }));

    const auto downloads = scratch("downloads");
    REQUIRE(core::fs::writeAtomic(downloads / "Blocked Pack.zip", "blocked pack bytes"));
    REQUIRE(content::imports::locateBlockedFiles(*plan, { wrong, downloads }));
    CHECK(findFile(*plan, "resourcepacks/Blocked Pack.zip")->localSource == downloads / "Blocked Pack.zip");
}

TEST_CASE("Import reads CurseForge loader quirks and refuses bad manifests")
{
    const auto manifest = [](const std::string& version, const std::string& loader, const std::string& overrides = "overrides") {
        return R"({"manifestType":"minecraftModpack","manifestVersion":1,"name":"P","files":[],"overrides":")" + overrides +
               R"(","minecraft":{"version":")" + version + R"(","modLoaders":[{"id":")" + loader + R"("}]}})";
    };
    auto neo = content::imports::planCurseForge(manifest("1.20.1..", "neoforge-1.20.1-47.1.84"));
    REQUIRE(neo);
    CHECK(neo->components[0].second == "1.20.1");
    CHECK(neo->components[1] == std::pair<std::string, std::string>("net.neoforged", "47.1.84"));
    CHECK(neo->warnings.size() == 1);

    auto fabric = content::imports::planCurseForge(manifest("1.21.1", "fabric-0.16.5"));
    REQUIRE(fabric);
    CHECK(fabric->components[1] == std::pair<std::string, std::string>("net.fabricmc.fabric-loader", "0.16.5"));

    auto recommended = content::imports::planCurseForge(manifest("1.12.2", "forge-recommended"));
    REQUIRE(recommended);
    CHECK(recommended->components[1] == std::pair<std::string, std::string>("net.minecraftforge", ""));

    auto unknown = content::imports::planCurseForge(manifest("1.12.2", "rift-1.0"));
    REQUIRE(unknown);
    CHECK(unknown->components.size() == 1);

    auto escape = content::imports::planCurseForge(manifest("1.20.1", "forge-47.2.0", "../../etc"));
    REQUIRE_FALSE(escape);
    CHECK(escape.error().find("security risk") != std::string::npos);
    CHECK_FALSE(content::imports::planCurseForge(R"({"manifestType":"other","manifestVersion":1})"));
}

TEST_CASE("Import plans a Modrinth index")
{
    const std::string index = R"({
        "formatVersion": 1, "game": "minecraft", "versionId": "2.0.1", "name": "Tiny",
        "files": [
            {"path": "mods/optional.jar", "hashes": {"sha1": "AB", "sha512": "CD"}, "env": {"client": "optional", "server": "required"},
             "downloads": ["https://cdn.modrinth.com/optional.jar"], "fileSize": 10},
            {"path": "mods/server.jar", "hashes": {"sha1": "1", "sha512": "2"}, "env": {"client": "unsupported", "server": "required"},
             "downloads": ["https://cdn.modrinth.com/server.jar"]},
            {"path": "resourcepacks\\pack.zip", "hashes": {"sha1": "3", "sha512": "4"},
             "downloads": ["https://cdn.modrinth.com/pack.zip", "https://github.com/pack.zip"]}
        ],
        "dependencies": {"minecraft": "1.20.4", "quilt-loader": "0.26.0"}
    })";
    auto plan = content::imports::planModrinth(index);
    REQUIRE(plan);
    CHECK(plan->name == "Tiny");
    CHECK(plan->version == "2.0.1");
    CHECK(plan->overrides == std::vector<std::string>{ "overrides", "client-overrides" });
    REQUIRE(plan->components.size() == 2);
    CHECK(plan->components[0] == std::pair<std::string, std::string>("net.minecraft", "1.20.4"));
    CHECK(plan->components[1] == std::pair<std::string, std::string>("org.quiltmc.quilt-loader", "0.26.0"));
    REQUIRE(plan->files.size() == 2);
    CHECK(plan->files[0].path == "resourcepacks/pack.zip");  // required files first, optional ones after
    CHECK(plan->files[0].urls.size() == 2);
    CHECK(plan->files[1].path == "mods/optional.jar");
    CHECK(plan->files[1].sha512 == "cd");
    CHECK(plan->files[1].size == 10);

    auto evil = content::imports::planModrinth(*core::fs::readText(g_data / "evil.modrinth.index.json"));
    REQUIRE_FALSE(evil);
    CHECK(evil.error().find("arbitrary location") != std::string::npos);

    auto unknownLoader = content::imports::planModrinth(R"({"formatVersion":1,"game":"minecraft","files":[],"dependencies":{"minecraft":"1.0","rift":"1"}})");
    REQUIRE_FALSE(unknownLoader);
    CHECK(unknownLoader.error().find("rift") != std::string::npos);
}

TEST_CASE("Import plans Prism and MultiMC instance zips")
{
    auto prism = content::imports::planPrism(g_data / "prism-instance.zip", "Zipped Instance/");
    REQUIRE(prism);
    CHECK(prism->type == PackType::Prism);
    CHECK(prism->name == "Zipped Instance");
    CHECK(prism->root == "Zipped Instance/");
    CHECK(prism->components.empty());  // mmc-pack.json comes along as is

    auto legacy = content::imports::planPrism(g_data / "multimc-legacy.zip", "");
    REQUIRE(legacy);
    CHECK(legacy->name == "Old MultiMC");
    REQUIRE(legacy->components.size() == 2);
    CHECK(legacy->components[0] == std::pair<std::string, std::string>("net.minecraft", "1.7.10"));
    CHECK(legacy->components[1] == std::pair<std::string, std::string>("net.minecraftforge", "10.13.4.1614"));
}

TEST_CASE("Import plans a packwiz pack")
{
    core::Job job;
    const auto packToml = (g_data / "packwiz" / "pack.toml").string();
    auto plan = content::imports::planPackwiz(packToml, readLocal, job);
    REQUIRE(plan);
    CHECK(plan->type == PackType::Packwiz);
    CHECK(plan->name == "Packwiz Test");
    REQUIRE(plan->components.size() == 2);
    CHECK(plan->components[0] == std::pair<std::string, std::string>("net.minecraft", "1.18.2"));
    CHECK(plan->components[1] == std::pair<std::string, std::string>("net.fabricmc.fabric-loader", "0.14.9"));

    // server-only and optional-off files are left out
    CHECK(plan->files.size() == 3);
    const auto* config = findFile(*plan, "config/my config.txt");
    REQUIRE(config);
    CHECK(config->urls.front() == (g_data / "packwiz" / "config" / "my config.txt").string());
    CHECK(config->sha256 == core::hash::sha256("hello\n"));
    const auto* borderless = findFile(*plan, "mods/borderless-mining-1.1.1+1.18.jar");
    REQUIRE(borderless);
    CHECK(borderless->urls.front().starts_with("https://cdn.modrinth.com/data/kYq5qkSL/"));
    CHECK(borderless->sha512.starts_with("c8fe6e15"));
    const auto* murmur = findFile(*plan, "mods/screenshot-to-clipboard-1.0.7-fabric.jar");
    REQUIRE(murmur);
    CHECK(murmur->sha1.empty());
    REQUIRE(plan->curseFiles.size() == 1);
    CHECK(plan->curseFiles[0].projectId == "238222");
    CHECK(plan->curseFiles[0].folder == "mods");
    CHECK(plan->curseFiles[0].fileName == "blocked-mod-1.0.jar");

    // over http the pack's relative paths become URLs (percent-encoded)
    std::vector<std::string> fetched;
    const auto overHttp = [&](const std::string& location) -> core::Result<std::string> {
        fetched.push_back(location);
        auto relative = location.substr(std::string("https://example.com/pack/").size());
        if (const auto space = relative.find("%20"); space != std::string::npos) {
            relative.replace(space, 3, " ");
        }
        return core::fs::readText(g_data / "packwiz" / relative);
    };
    auto remote = content::imports::planPackwiz("https://example.com/pack/pack.toml", overHttp, job);
    REQUIRE(remote);
    CHECK(fetched.at(1) == "https://example.com/pack/index.toml");
    CHECK(findFile(*remote, "config/my config.txt")->urls.front() == "https://example.com/pack/config/my%20config.txt");

    // a metafile that doesn't match its index hash is refused
    const auto tampered = [&](const std::string& location) -> core::Result<std::string> {
        auto text = readLocal(location);
        if (text && location.ends_with("borderless-mining.pw.toml")) {
            *text += "\n# changed\n";
        }
        return text;
    };
    auto bad = content::imports::planPackwiz(packToml, tampered, job);
    REQUIRE_FALSE(bad);
    CHECK(bad.error().find("hash") != std::string::npos);
}

TEST_CASE("Import fails cleanly on missing or unknown sources")
{
    core::Job job;
    auto missing = content::importInstance("/nonexistent/pack.mrpack", job);
    REQUIRE_FALSE(missing);
    CHECK(missing.error() == "There is no file /nonexistent/pack.mrpack.");

    const auto dir = scratch("unknown");
    REQUIRE(core::fs::writeAtomic(dir / "readme.txt", "hi"));
    REQUIRE(core::zip::create(dir / "unknown.zip", { { "readme.txt", dir / "readme.txt" } }));
    auto unknown = content::importInstance((dir / "unknown.zip").string(), job);
    REQUIRE_FALSE(unknown);
    CHECK(unknown.error().find("isn't a modpack") != std::string::npos);
}

TEST_CASE("Import plans a real Modrinth pack [net]")
{
    core::Job job;
    const auto dir = scratch("mrpack");
    const auto archive = dir / "fo.mrpack";
    REQUIRE(net::downloadAll({ { "https://cdn.modrinth.com/data/1KVo5zza/versions/37TmHvhB/Fabulously.Optimized-v8.2.0.mrpack", archive,
                                 {}, {}, "57764c105ff999ced4c7e2069e36dcf226896fbb3df4eb82cbb2907630dbf7be31b61ba66ecbc0048b42ba3d0c715e03eed872883d32ba1eb2216fc0f0d4199d",
                                 182799, {} } },
                              job));
    auto detected = content::imports::detect(*core::zip::list(archive));
    REQUIRE(detected);
    CHECK(detected->type == PackType::Modrinth);
    auto plan = content::imports::planModrinth(*core::zip::read(archive, "modrinth.index.json"));
    REQUIRE(plan);
    CHECK(plan->name == "Fabulously Optimized");
    CHECK(plan->components[0] == std::pair<std::string, std::string>("net.minecraft", "1.21.4"));
    REQUIRE(plan->components.size() == 2);
    CHECK(plan->components[1].first == "net.fabricmc.fabric-loader");
    REQUIRE(plan->files.size() > 10);
    const bool sodium = std::ranges::find_if(plan->files, [](const auto& f) { return f.path.starts_with("mods/sodium"); }) != plan->files.end();
    CHECK(sodium);
    for (const auto& file : plan->files) {
        CHECK(content::imports::staysInside(file.path));
        CHECK(file.sha512.size() == 128);
        CHECK(file.urls.front().starts_with("https://"));
    }
    const auto entries = *core::zip::list(archive);
    CHECK(std::ranges::any_of(entries, [](const auto& e) { return e.name.starts_with("overrides/"); }));
}
