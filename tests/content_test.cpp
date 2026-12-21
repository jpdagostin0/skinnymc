// SPDX-License-Identifier: GPL-3.0-only
#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>

#include "content/ModInfo.h"
#include "content/PackMeta.h"
#include "content/Packwiz.h"
#include "content/Platforms.h"
#include "content/Resources.h"
#include "core/Fs.h"
#include "core/Job.h"
#include "core/Zip.h"
#include "instances/Instance.h"

namespace fs = std::filesystem;

namespace {

const fs::path s_testdata = SKINNY_TESTDATA;

/// A scratch instance (instance.cfg + minecraft/) that is deleted afterwards.
struct ScratchInstance {
    fs::path dir;
    std::shared_ptr<instances::Instance> instance;

    explicit ScratchInstance(const std::string& name)
    {
        const char* tmp = std::getenv("TMPDIR");
        dir = fs::path(tmp ? tmp : "/tmp") / ("content-test-" + name);
        fs::remove_all(dir);
        fs::create_directories(dir / "minecraft");
        REQUIRE(core::fs::writeAtomic(dir / "instance.cfg", "[General]\nname=" + name + "\nInstanceType=OneSix\n"));
        instance = instances::Instance::load(dir).value();
    }
    ~ScratchInstance() { fs::remove_all(dir); }
    ScratchInstance(const ScratchInstance&) = delete;
    ScratchInstance& operator=(const ScratchInstance&) = delete;

    fs::path folder(content::Kind kind) const
    {
        const auto path = content::folder(*instance, kind);
        fs::create_directories(path);
        return path;
    }
};

const content::LocalResource* byFile(const std::vector<content::LocalResource>& list, const std::string& name)
{
    for (const auto& resource : list) {
        if (resource.file.filename() == name) {
            return &resource;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("content: resource packs from the old tests")
{
    ScratchInstance scratch("packs");
    const auto packs = scratch.folder(content::Kind::ResourcePack);
    const auto source = s_testdata / "Resources";
    fs::copy(source / "test_resource_pack_idk.zip", packs / "test_resource_pack_idk.zip");
    fs::copy(source / "test_folder", packs / "test_folder", fs::copy_options::recursive);
    fs::copy(source / "another_test_folder", packs / "another_test_folder", fs::copy_options::recursive);
    fs::copy(source / "test_resource_pack_idk.zip", packs / "off.zip.disabled");
    REQUIRE(core::fs::writeAtomic(packs / "notes.txt", "not a pack"));

    const auto list = content::scan(*scratch.instance, content::Kind::ResourcePack);
    REQUIRE(list);
    CHECK(list->size() == 4);
    const auto* zip = byFile(*list, "test_resource_pack_idk.zip");
    REQUIRE(zip);
    CHECK(zip->name == "test_resource_pack_idk");
    CHECK(zip->description ==
          "um dois, feijão com arroz, três quatro, feijão no prato, cinco seis, café inglês, sete oito, comer biscoito, nove dez "
          "comer pastéis!!");
    CHECK(byFile(*list, "test_folder")->description == "Some resource pack maybe");
    // a UTF-8 BOM and CRLF line ends
    CHECK(byFile(*list, "another_test_folder")->description ==
          "o quartel pegou fogo, policia deu sinal, acode acode acode a bandeira nacional");
    const auto* off = byFile(*list, "off.zip.disabled");
    REQUIRE(off);
    CHECK_FALSE(off->enabled);
    CHECK(off->name == "off");
    CHECK(list->front().name == "another_test_folder");  // sorted by name
}

TEST_CASE("content: pack.mcmeta text components")
{
    CHECK(content::packmeta::parse(R"({"pack":{"pack_format":15,"description":["A ",{"text":"b","bold":true,"extra":[{"text":"c"}]}]}})")
              ->description == "A bc");
    const auto trailing = content::packmeta::parse(R"({"pack":{"pack_format":1,"description":{"text":"x"}}} trailing)");
    REQUIRE(trailing);
    CHECK(trailing->description == "x");
    CHECK(content::packmeta::parse(R"({"pack":{"pack_format":1,"description":true}})")->description == "true");
    CHECK_FALSE(content::packmeta::parse(R"({"nopack":{}})"));
}

TEST_CASE("content: shader packs")
{
    ScratchInstance scratch("shaders");
    const auto shaders = scratch.folder(content::Kind::ShaderPack);
    const auto source = s_testdata / "ShaderPackParse";
    fs::copy(source / "shaderpack1.zip", shaders / "shaderpack1.zip");
    fs::copy(source / "shaderpack2", shaders / "shaderpack2", fs::copy_options::recursive);
    REQUIRE(core::fs::writeAtomic(shaders / "shaderpack1.zip.txt", "options"));
    const auto list = content::scan(*scratch.instance, content::Kind::ShaderPack);
    REQUIRE(list);
    REQUIRE(list->size() == 2);
    CHECK((*list)[0].name == "shaderpack1");
    CHECK((*list)[1].name == "shaderpack2");
}

TEST_CASE("content: mod metadata formats")
{
    using namespace content::modinfo;
    const auto fabric = readFabric(R"({"schemaVersion":1,"id":"sodium","version":"0.6","name":"Sodium","description":"fast",
        "authors":["JellySquid",{"name":"IMS"}],"icon":{"16":"small.png","128":"big.png","64":"mid.png"},
        "depends":{"fabricloader":"*","fabric-api":"*","minecraft":"1.21","cloth-config":"*"}})");
    CHECK(fabric.name == "Sodium");
    CHECK(fabric.authors == std::vector<std::string>{ "JellySquid", "IMS" });
    CHECK(fabric.iconFile == "big.png");
    CHECK(fabric.dependencies == std::vector<std::string>{ "cloth-config" });
    CHECK(readFabric(R"({"id":"x","icon":"i.png"})").iconFile.empty());  // schemaVersion 0 has no icon

    const auto quilt = readQuilt(R"({"schema_version":1,"quilt_loader":{"id":"q","version":"1","metadata":{"name":"Q",
        "contributors":{"Ann":"Owner"},"icon":"assets/q/icon.png"}},"depends":["minecraft",{"id":"dep"},{"id":"opt","optional":true}]})");
    CHECK(quilt.name == "Q");
    CHECK(quilt.iconFile == "assets/q/icon.png");
    CHECK(quilt.authors == std::vector<std::string>{ "Ann" });
    CHECK(quilt.dependencies == std::vector<std::string>{ "dep" });

    const auto toml = readModsToml(R"(
modLoader="javafml"
logoFile="logo.png"
authors="Someone"
[[mods]]
modId="jei"
version="${file.jarVersion}"
displayName="Just Enough Items"
description='''Items'''
[[dependencies.jei]]
modId="forge"
mandatory=true
[[dependencies.jei]]
modId="lib"
type="required"
[[dependencies.jei]]
modId="optional"
mandatory=false
)");
    CHECK(toml.name == "Just Enough Items");
    CHECK(toml.iconFile == "logo.png");
    CHECK(toml.authors == std::vector<std::string>{ "Someone" });
    CHECK(toml.dependencies == std::vector<std::string>{ "lib" });
    CHECK(manifestVersion("Manifest-Version: 1.0\r\nImplementation-Version: 19.21\r\n") == "19.21");
    CHECK(manifestVersion("Manifest-Version: 1.0\n") == "NONE");

    const auto oldInfo = readMcModInfo(R"j([{"modid":"mod_old","name":"Old","version":"1","logoFile":"/logo.png","requiredMods":["Forge","mod_dep@[1,)"]}])j");
    CHECK(oldInfo.modId == "old");
    CHECK(oldInfo.iconFile == "/logo.png");
    CHECK(oldInfo.dependencies == std::vector<std::string>{ "dep" });
    const auto newInfo = readMcModInfo(R"({"modListVersion":2,"modList":[{"modid":"n","name":"Example Mod","authorList":["A"]}]})");
    CHECK(newInfo.modId == "n");
    CHECK(newInfo.name.empty());
    CHECK(newInfo.authors == std::vector<std::string>{ "A" });
}

TEST_CASE("content: mods, .pw.toml metadata, enable/disable, remove and icons")
{
    ScratchInstance scratch("mods");
    const auto mods = scratch.folder(content::Kind::Mod);
    const auto staging = scratch.dir / "staging";
    fs::create_directories(staging);
    REQUIRE(core::fs::writeAtomic(staging / "fabric.mod.json",
                                  R"({"schemaVersion":1,"id":"demo","version":"1.2.3","name":"Demo Mod","icon":"assets/demo/icon.png"})"));
    REQUIRE(core::fs::writeAtomic(staging / "icon.png", "PNGDATA"));
    REQUIRE(core::zip::create(mods / "demo-1.2.3.jar", { { "fabric.mod.json", staging / "fabric.mod.json" },
                                                         { "assets/demo/icon.png", staging / "icon.png" } }));
    REQUIRE(core::fs::writeAtomic(staging / "mods.toml", "[[mods]]\nmodId=\"forgy\"\nversion=\"${file.jarVersion}\"\n"));
    REQUIRE(core::fs::writeAtomic(staging / "MANIFEST.MF", "Implementation-Version: 4.5\n"));
    REQUIRE(core::zip::create(mods / "forgy.jar", { { "META-INF/mods.toml", staging / "mods.toml" },
                                                    { "META-INF/MANIFEST.MF", staging / "MANIFEST.MF" } }));
    fs::copy(s_testdata / "Resources" / "supercoolmod.jar", mods / "supercoolmod.jar");  // not a zip at all
    fs::create_directories(mods / ".index");
    fs::copy(s_testdata / "Packwiz" / "borderless-mining.pw.toml", mods / ".index" / "borderless-mining.pw.toml");
    REQUIRE(core::fs::writeAtomic(mods / "borderless-mining-1.1.1+1.18.jar", "not a zip"));

    auto list = content::scan(*scratch.instance, content::Kind::Mod);
    REQUIRE(list);
    REQUIRE(list->size() == 4);
    const auto* demo = byFile(*list, "demo-1.2.3.jar");
    REQUIRE(demo);
    CHECK(demo->name == "Demo Mod");
    CHECK(demo->version == "1.2.3");
    CHECK(content::iconData(*demo).value() == "PNGDATA");
    CHECK(byFile(*list, "forgy.jar")->version == "4.5");
    CHECK(byFile(*list, "forgy.jar")->name == "forgy");
    CHECK(byFile(*list, "supercoolmod.jar")->name == "supercoolmod");
    CHECK_FALSE(content::iconData(*byFile(*list, "supercoolmod.jar")));
    const auto* mining = byFile(*list, "borderless-mining-1.1.1+1.18.jar");
    REQUIRE(mining);
    CHECK(mining->name == "Borderless Mining");
    REQUIRE(mining->platform);
    CHECK(mining->platform->provider == "modrinth");
    CHECK(mining->platform->projectId == "kYq5qkSL");
    CHECK(mining->platform->versionId == "ug2qKTPR");
    CHECK(mining->platform->slug == "borderless-mining");

    auto copy = *demo;
    REQUIRE(content::setEnabled(copy, false));
    CHECK(fs::exists(mods / "demo-1.2.3.jar.disabled"));
    CHECK_FALSE(copy.enabled);
    REQUIRE(content::setEnabled(copy, true));
    CHECK(fs::exists(mods / "demo-1.2.3.jar"));

    REQUIRE(content::remove(*scratch.instance, *mining));
    CHECK_FALSE(fs::exists(mods / "borderless-mining-1.1.1+1.18.jar"));
    CHECK_FALSE(fs::exists(mods / ".index" / "borderless-mining.pw.toml"));
    CHECK(content::scan(*scratch.instance, content::Kind::Mod)->size() == 3);
}

TEST_CASE("content: packwiz files from the old tests")
{
    const auto modrinth = content::packwiz::read(s_testdata / "Packwiz" / "borderless-mining.pw.toml");
    REQUIRE(modrinth);
    CHECK(modrinth->name == "Borderless Mining");
    CHECK(modrinth->filename == "borderless-mining-1.1.1+1.18.jar");
    CHECK(modrinth->side == "client");
    CHECK(modrinth->hashFormat == "sha512");
    CHECK(modrinth->provider == "modrinth");

    const auto flame = content::packwiz::read(s_testdata / "Packwiz" / "screenshot-to-clipboard-fabric.pw.toml");
    REQUIRE(flame);
    CHECK(flame->provider == "curseforge");
    CHECK(flame->fileId == "3509043");
    CHECK(flame->projectId == "327154");
    CHECK(flame->side == "both");
    CHECK(flame->hash == "1781245820");

    // what Prism writes, byte for byte
    content::packwiz::Entry entry{ .slug = "sodium",
                                   .name = "Sodium",
                                   .filename = "sodium.jar",
                                   .side = "client",
                                   .loaders = { "quilt", "fabric" },
                                   .mcVersions = { "1.21.4", "1.21.10", "1.21" },
                                   .releaseType = "Release",
                                   .versionNumber = "0.6",
                                   .dependencies = { { .addonId = "P7dR8mSH", .type = "REQUIRED", .version = "" } },
                                   .mode = "url",
                                   .url = "https://cdn/x.jar",
                                   .hashFormat = "sha512",
                                   .hash = "abc",
                                   .provider = "modrinth",
                                   .projectId = "AANobbMI",
                                   .fileId = "v1" };
    CHECK(content::packwiz::serialize(entry) == R"(filename = 'sodium.jar'
name = 'Sodium'
side = 'client'
x-prismlauncher-loaders = [ 'fabric', 'quilt' ]
x-prismlauncher-lock-update = false
x-prismlauncher-mc-versions = [ '1.21', '1.21.4', '1.21.10' ]
x-prismlauncher-release-type = 'Release'
x-prismlauncher-version-number = '0.6'

[download]
hash = 'abc'
hash-format = 'sha512'
mode = 'url'
url = 'https://cdn/x.jar'

[update.modrinth]
mod-id = 'AANobbMI'
version = 'v1'

[[x-prismlauncher-dependencies]]
addonId = 'P7dR8mSH'
type = 'REQUIRED')");
}
