// SPDX-License-Identifier: GPL-3.0-only
#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <string>

#include <unistd.h>

#include "core/Config.h"
#include "core/Fs.h"
#include "core/Ini.h"
#include "core/Json.h"
#include "core/Paths.h"
#include "game/Accounts.h"
#include "instances/InstanceList.h"
#include "instances/ReloadWarnings.h"

namespace {

namespace fs = std::filesystem;

const fs::path s_reference = "/home/jp/.cache/slimtest-create";

/// Points the program at a hard-linked copy of the reference data dir (instances, accounts, global config) for
/// the test's lifetime, then back at the test run's scratch dir.
class DataCopy {
   public:
    DataCopy()
    {
        static int s_counter = 0;
        m_previous = core::paths::data();
        m_dir = fs::temp_directory_path() / ("instances-test-" + std::to_string(::getpid()) + "-" + std::to_string(++s_counter));
        fs::create_directories(m_dir);
        const auto options = fs::copy_options::recursive | fs::copy_options::create_hard_links;
        for (const auto* name : { "instances", "accounts.json", "skinnymc.cfg" }) {
            fs::copy(s_reference / name, m_dir / name, options);
        }
        REQUIRE(core::paths::init(m_dir));
        REQUIRE(core::loadGlobalConfig());
        REQUIRE(instances::InstanceList::get().reload());
    }
    DataCopy(const DataCopy&) = delete;
    DataCopy& operator=(const DataCopy&) = delete;
    ~DataCopy()
    {
        (void)core::paths::init(m_previous);
        (void)core::loadGlobalConfig();
        (void)instances::InstanceList::get().reload();
        std::error_code error;
        fs::remove_all(m_dir, error);
    }
    const fs::path& dir() const { return m_dir; }

   private:
    fs::path m_previous;
    fs::path m_dir;
};

bool referenceAvailable()
{
    std::error_code error;
    return fs::exists(s_reference / "instances", error);
}

core::Ini readCfg(const instances::Instance& instance)
{
    auto ini = core::Ini::load(instance.dir() / "instance.cfg");
    REQUIRE(ini);
    return *ini;
}

}  // namespace

TEST_CASE("instances: reload finds the reference instances")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    auto& list = instances::InstanceList::get();
    const auto all = list.all();
    REQUIRE(all.size() == 2);
    CHECK(all[0]->name() == "1.19.2 Forge");
    CHECK(all[1]->name() == "1.21.4 Fabric");
    CHECK(all[0]->id() == "1.19.2 Forge");
    CHECK(list.find("1.21.4 Fabric") == all[1]);
    CHECK(list.find("nope") == nullptr);
    CHECK(all[1]->gameDir() == data.dir() / "instances" / "1.21.4 Fabric" / "minecraft");
    CHECK(instances::reloadWarnings().empty());
}

TEST_CASE("instances: reload skips broken instances with a warning")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    REQUIRE(core::fs::writeAtomic(data.dir() / "instances" / "broken" / "instance.cfg", "[General]\nInstanceType=Legacy\nname=Broken\n"));
    REQUIRE(core::fs::ensureDir(data.dir() / "instances" / "not-an-instance"));
    REQUIRE(instances::InstanceList::get().reload());
    CHECK(instances::InstanceList::get().all().size() == 2);
    const auto warnings = instances::reloadWarnings();
    REQUIRE(warnings.size() == 1);
    CHECK(warnings[0].find("broken") != std::string::npos);
}

TEST_CASE("instances: settings follow Prism's override groups")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    auto fabric = instances::InstanceList::get().find("1.21.4 Fabric");
    REQUIRE(fabric);

    // The file has MaxMemAlloc=4096 but OverrideMemory=false: the global value counts.
    CHECK(fabric->setting("MaxMemAlloc") == core::settingDefault("MaxMemAlloc"));
    fabric->config().set("OverrideMemory", "true");
    CHECK(fabric->setting("MaxMemAlloc") == "4096");
    fabric->config().set("OverrideMemory", "false");

    // OverrideJavaLocation=true: the instance's Java and its cached check results.
    CHECK(fabric->setting("JavaPath") == "/home/jp/.cache/slimtest-create/java/java-runtime-delta/bin/java");
    CHECK(fabric->setting("JavaVersion") == "21.0.13.1");
    // Gateless passthroughs are always global; instance-only keys use Prism's defaults.
    CHECK(fabric->setting("ConsoleMaxLines") == "100000");
    CHECK(fabric->setting("AutomaticJava") == "true");
    CHECK(fabric->setting("JoinServerOnLaunchAddress").empty());
    CHECK(fabric->setting("UseLatestMinecraftVersionType") == "release");

    auto forge = instances::InstanceList::get().find("1.19.2 Forge");
    REQUIRE(forge);
    CHECK(forge->setting("AutomaticJava") == "false");
    CHECK(forge->setting("MinecraftWinWidth") == "854");
    CHECK(forge->setting("LowMemWarning") == "true");
    // Global values come through when the instance doesn't override.
    core::globalConfig().set("JvmArgs", "-Dglobal=1");
    CHECK(forge->setting("JvmArgs") == "-Dglobal=1");
    // Prism's older key names still count.
    forge->config().set("OverrideWindow", "true");
    forge->config().set("MCWindowWidth", "1000");
    CHECK(forge->setting("MinecraftWinWidth") == "1000");
}

TEST_CASE("instances: setOverride/clearOverride write Prism's keys")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    auto forge = instances::InstanceList::get().find("1.19.2 Forge");
    REQUIRE(forge);
    const auto before = readCfg(*forge).values();

    forge->setOverride("MaxMemAlloc", "6144");
    forge->setOverride("MinMemAlloc", "1024");
    forge->setOverride("JvmArgs", "-XX:+UseG1GC");
    CHECK(forge->setting("MaxMemAlloc") == "6144");
    CHECK(forge->setting("JvmArgs") == "-XX:+UseG1GC");
    auto cfg = readCfg(*forge);
    CHECK(cfg.get("OverrideMemory", "") == "true");
    CHECK(cfg.get("MaxMemAlloc", "") == "6144");
    CHECK(cfg.get("MinMemAlloc", "") == "1024");
    CHECK(cfg.get("OverrideJavaArgs", "") == "true");
    CHECK(cfg.get("JvmArgs", "") == "-XX:+UseG1GC");

    forge->clearOverride("OverrideMemory");
    forge->clearOverride("JavaArgs");
    CHECK(forge->setting("MaxMemAlloc") == core::settingDefault("MaxMemAlloc"));
    cfg = readCfg(*forge);
    CHECK(cfg.get("OverrideMemory", "") == "false");
    CHECK(cfg.get("OverrideJavaArgs", "") == "false");
    CHECK_FALSE(cfg.get("MaxMemAlloc"));
    CHECK_FALSE(cfg.get("MinMemAlloc"));
    CHECK_FALSE(cfg.get("JvmArgs"));
    // Apart from the two flags, the file is as before.
    auto after = cfg.values();
    after.erase("OverrideMemory");
    after.erase("OverrideJavaArgs");
    CHECK(after == before);
}

TEST_CASE("instances: name and play time")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    auto forge = instances::InstanceList::get().find("1.19.2 Forge");
    REQUIRE(forge);
    CHECK(forge->lastLaunch() == 0);
    forge->recordLaunch(1766000000000, 90);
    forge->recordLaunch(1766000500000, 30);
    CHECK(forge->lastLaunch() == 1766000500000);
    auto cfg = readCfg(*forge);
    CHECK(cfg.get("lastLaunchTime", "") == "1766000500000");
    CHECK(cfg.get("lastTimePlayed", "") == "30");
    CHECK(cfg.get("totalTimePlayed", "") == "120");

    CHECK_FALSE(forge->setName("   "));
    REQUIRE(forge->setName(" Renamed "));
    CHECK(forge->name() == "Renamed");
    CHECK(readCfg(*forge).get("name", "") == "Renamed");
}

TEST_CASE("instances: copy, remove and groups")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    auto& list = instances::InstanceList::get();
    auto fabric = list.find("1.21.4 Fabric");
    REQUIRE(fabric);
    fabric->recordLaunch(1766000000000, 50);
    REQUIRE(list.setGroup("1.21.4 Fabric", "Modded"));

    auto copy = list.copy("1.21.4 Fabric", "My: Copy");
    REQUIRE(copy);
    CHECK((*copy)->id() == "My_ Copy");
    CHECK((*copy)->name() == "My: Copy");
    CHECK(fs::exists((*copy)->dir() / "mmc-pack.json"));
    const auto cfg = readCfg(**copy);
    CHECK(cfg.get("uuid", "") != readCfg(*fabric).get("uuid", ""));
    CHECK(cfg.get("uuid", "").size() == 32);
    CHECK_FALSE(cfg.get("lastLaunchTime"));
    CHECK_FALSE(cfg.get("totalTimePlayed"));
    CHECK(cfg.get("JavaPath", "") == readCfg(*fabric).get("JavaPath", ""));
    CHECK(list.group((*copy)->id()) == "Modded");
    CHECK(list.all().size() == 3);

    // A second copy with the same name gets a unique directory.
    auto copy2 = list.copy("1.21.4 Fabric", "My: Copy");
    REQUIRE(copy2);
    CHECK((*copy2)->id() == "My_ Copy (2)");

    // Groups round trip through instgroups.json in Prism's format.
    auto groups = core::readJson(data.dir() / "instgroups.json");
    REQUIRE(groups);
    CHECK((*groups)["formatVersion"] == "1");
    CHECK((*groups)["groups"]["Modded"]["hidden"] == false);
    CHECK((*groups)["groups"]["Modded"]["instances"].size() == 3);
    REQUIRE(list.reload());
    CHECK(list.group("1.21.4 Fabric") == "Modded");
    CHECK(list.group("1.19.2 Forge").empty());
    REQUIRE(list.setGroup("1.21.4 Fabric", ""));
    CHECK(list.group("1.21.4 Fabric").empty());

    const auto copyDir = (*copy)->dir();
    REQUIRE(list.remove("My_ Copy"));
    CHECK_FALSE(fs::exists(copyDir));
    CHECK(list.find("My_ Copy") == nullptr);
    CHECK(list.group("My_ Copy").empty());
    CHECK_FALSE(list.remove("My_ Copy"));
    REQUIRE(list.reload());
    CHECK(list.all().size() == 3);
    // The original is untouched.
    CHECK(fs::exists(s_reference / "instances" / "1.21.4 Fabric" / "instance.cfg"));
    CHECK_FALSE(fs::exists(s_reference / "instgroups.json"));
}

TEST_CASE("instances: createEmpty writes Prism's instance.cfg")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    auto& list = instances::InstanceList::get();
    auto empty = list.createEmpty("Imported Pack");
    REQUIRE(empty);
    const auto cfg = readCfg(**empty);
    CHECK(cfg.get("ConfigVersion", "") == "1.3");
    CHECK(cfg.get("InstanceType", "") == "OneSix");
    CHECK(cfg.get("name", "") == "Imported Pack");
    CHECK(cfg.get("uuid", "").size() == 32);
    CHECK(cfg.values().size() == 4);
    CHECK(list.find("Imported Pack") == *empty);
    CHECK_FALSE(list.createEmpty("  "));
}

TEST_CASE("instances: create resolves through meta or leaves nothing behind [net]")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    auto& list = instances::InstanceList::get();
    core::Job job;
    CHECK_FALSE(list.create({ .name = "No Version" }, job));
    auto created = list.create({ .name = "Vanilla", .minecraftVersion = "1.21.4", .group = "G" }, job);
    if (created) {
        CHECK(fs::exists((*created)->dir() / "mmc-pack.json"));
        CHECK(list.group("Vanilla") == "G");
    } else {
        // Until meta resolves, creation must fail without leaving anything behind.
        CHECK_FALSE(fs::exists(data.dir() / "instances" / "Vanilla"));
        CHECK(list.find("Vanilla") == nullptr);
    }
}

TEST_CASE("accounts: offline accounts in Prism's accounts.json")
{
    if (!referenceAvailable()) {
        return;
    }
    DataCopy data;
    namespace accounts = game::accounts;
    CHECK(accounts::offlineUuid("Tester") == "f3d28cb072253cb1baeb2dadd2be89ae");

    // An MSA entry left over from Prism is kept in the file but not listed.
    auto file = core::readJson(data.dir() / "accounts.json");
    REQUIRE(file);
    (*file)["accounts"].push_back(
        { { "type", "MSA" }, { "msa-client-id", "x" }, { "profile", { { "id", "abc" }, { "name", "Online" } } } });
    REQUIRE(core::writeJson(data.dir() / "accounts.json", *file));

    auto list = accounts::load();
    REQUIRE(list);
    REQUIRE(list->size() == 1);
    CHECK((*list)[0].name == "Tester");
    CHECK((*list)[0].uuid == accounts::offlineUuid("Tester"));
    CHECK((*list)[0].active);
    CHECK(accounts::active()->name == "Tester");

    CHECK_FALSE(accounts::add("bad name"));
    CHECK_FALSE(accounts::add("seventeen_chars_x"));
    CHECK_FALSE(accounts::add(""));
    auto steve = accounts::add("Steve_2");
    REQUIRE(steve);
    CHECK(steve->uuid == accounts::offlineUuid("Steve_2"));
    CHECK_FALSE(steve->active);
    auto again = accounts::add("Steve_2");
    REQUIRE(again);
    CHECK(again->uuid == steve->uuid);
    REQUIRE(accounts::load()->size() == 2);

    REQUIRE(accounts::setActive(steve->uuid));
    CHECK(accounts::active()->name == "Steve_2");
    CHECK_FALSE(accounts::setActive("0123"));

    // The file stays in Prism's format.
    file = core::readJson(data.dir() / "accounts.json");
    REQUIRE(file);
    CHECK((*file)["formatVersion"] == 3);
    REQUIRE((*file)["accounts"].size() == 3);
    const auto& entry = (*file)["accounts"][2];
    CHECK(entry["type"] == "Offline");
    CHECK(entry["active"] == true);
    CHECK(entry["profile"]["id"] == steve->uuid);
    CHECK(entry["profile"]["name"] == "Steve_2");
    CHECK(entry["profile"]["capes"].is_array());
    CHECK(entry["profile"]["skin"]["url"] == "");
    CHECK(entry["ygg"]["token"] == "0");
    CHECK(entry["ygg"]["extra"]["userName"] == "Steve_2");
    CHECK(entry["ygg"]["extra"]["clientToken"].get<std::string>().size() == 32);
    CHECK(entry["ygg"]["iat"].is_number_integer());
    CHECK(entry["entitlement"]["ownsMinecraft"] == true);
    CHECK_FALSE((*file)["accounts"][0].contains("active"));
    CHECK((*file)["accounts"][1]["type"] == "MSA");

    REQUIRE(accounts::remove(steve->uuid));
    CHECK_FALSE(accounts::remove(steve->uuid));
    list = accounts::load();
    REQUIRE(list);
    REQUIRE(list->size() == 1);
    CHECK_FALSE((*list)[0].active);
    CHECK(accounts::active()->name == "Tester");
    REQUIRE(accounts::remove(accounts::offlineUuid("Tester")));
    CHECK_FALSE(accounts::active());
    // The first account added to an empty list becomes active.
    auto alex = accounts::add("Alex");
    REQUIRE(alex);
    CHECK(alex->active);
    file = core::readJson(data.dir() / "accounts.json");
    REQUIRE(file);
    CHECK((*file)["accounts"].size() == 2);
}
