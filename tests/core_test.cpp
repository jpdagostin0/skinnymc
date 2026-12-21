// SPDX-License-Identifier: GPL-3.0-only
#include <doctest/doctest.h>

#include <filesystem>

#include "core/Fs.h"
#include "core/Hash.h"
#include "core/Ini.h"
#include "core/Version.h"
#include "net/Http.h"

TEST_CASE("Ini reads and writes QSettings' format")
{
    const auto ini = core::Ini::parse("[General]\nname=My \\\"Pack\\\"\nJvmArgs=\"-Da=1, -Db=2\"\nempty=\nlist=a, b\n"
                                      "escaped=\"x\\\\y\\n\"\n\n[Group]\nkey=v\n");
    CHECK(ini.get("name", "") == "My \"Pack\"");
    CHECK(ini.get("JvmArgs", "") == "-Da=1, -Db=2");
    CHECK(ini.get("empty", "?") == "");
    CHECK(ini.get("list", "") == "a, b");
    CHECK(ini.get("escaped", "") == "x\\y\n");
    CHECK(ini.get("Group/key", "") == "v");

    core::Ini out;
    out.set("name", "a,b");
    out.set("plain", "-Xmx2G");
    out.set("quote", "say \"hi\"");
    out.set("at", "@home");
    CHECK(out.serialize() == "[General]\nat=@@home\nname=\"a,b\"\nplain=-Xmx2G\nquote=say \\\"hi\\\"\n");
    const auto back = core::Ini::parse(out.serialize());
    CHECK(back.get("name", "") == "a,b");
    CHECK(back.get("quote", "") == "say \"hi\"");
    CHECK(back.get("at", "") == "@home");
}

TEST_CASE("Ini round-trips Prism's instance.cfg files")
{
    namespace fs = std::filesystem;
    const fs::path instances = "/home/jp/.cache/slimtest-create/instances";
    std::error_code error;
    if (!fs::exists(instances, error)) {
        return;
    }
    for (const auto& entry : fs::directory_iterator(instances)) {
        const auto file = entry.path() / "instance.cfg";
        auto text = core::fs::readText(file);
        if (!text) {
            continue;
        }
        CAPTURE(file);
        CHECK(core::Ini::parse(*text).serialize() == *text);
    }
}

TEST_CASE("Version orders like Prism")
{
    using core::Version;
    CHECK(Version("1.20.1") > Version("1.20"));
    CHECK(Version("1.20") > Version("1.20-pre1"));
    CHECK(Version("1.20 Pre-Release 1") < Version("1.20"));
    CHECK(Version("1.9") < Version("1.10"));
    CHECK(Version("0.16.10") > Version("0.16.10-beta.1"));
    CHECK(Version("1.0.0+build") == Version("1.0.0"));
}

TEST_CASE("Hashes")
{
    CHECK(core::hash::sha1("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(core::hash::sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(core::hash::sha512("").substr(0, 16) == "cf83e1357eefb8bd");
}

TEST_CASE("HTTPS through wolfSSL [net]")
{
    auto index = net::getJson("https://meta.prismlauncher.org/v1/index.json");
    REQUIRE(index.has_value());
    CHECK(index->contains("packages"));
    CHECK_FALSE(net::get("https://expired.badssl.com/").has_value());
}
