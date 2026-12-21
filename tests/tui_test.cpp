// SPDX-License-Identifier: GPL-3.0-only
#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/screen.hpp>
#include <miniz.h>

#include "cli/Printer.h"
#include "tui/App.h"
#include "tui/Dialogs.h"
#include "tui/Image.h"
#include "tui/JobView.h"
#include "tui/LogView.h"
#include "tui/Kitty.h"
#include "tui/MainView.h"
#include "tui/ResourcePage.h"
#include "tui/VersionArt.h"
#include "tui/VersionPicker.h"
#include "tui/Views.h"

namespace {

std::string png(int width, int height, const std::vector<std::uint8_t>& rgba)
{
    size_t size = 0;
    void* data = tdefl_write_image_to_png_file_in_memory(rgba.data(), width, height, 4, &size);
    std::string out(static_cast<const char*>(data), size);
    mz_free(data);
    return out;
}

/// Renders \a element on a 120x34 screen; with SKINNY_TUI_SHOTS set, also saves the text to <dir>/<name>.txt.
std::string shot(const std::string& name, ftxui::Element element)
{
    // pictures would start downloads; the views must work without them
    setenv("SKINNYMC_IMAGES", "0", 1);
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(120), ftxui::Dimension::Fixed(34));
    ftxui::Render(screen, element);
    // a second pass: list views size themselves from the previous frame
    std::string text;
    for (int y = 0; y < screen.dimy(); ++y) {
        std::string line;
        for (int x = 0; x < screen.dimx(); ++x) {
            line += screen.PixelAt(x, y).character.empty() ? " " : screen.PixelAt(x, y).character;
        }
        while (!line.empty() && line.back() == ' ') {
            line.pop_back();
        }
        text += line + "\n";
    }
    if (const char* dir = std::getenv("SKINNY_TUI_SHOTS")) {
        std::ofstream(std::filesystem::path(dir) / (name + ".txt")) << text;
    }
    return text;
}

std::string shot(const std::string& name, const ftxui::Component& view)
{
    shot(name, view->Render());
    return shot(name, view->Render());
}

meta::VersionEntry entry(std::string uid, std::string version, std::string type, std::vector<meta::Require> requires_ = {})
{
    meta::VersionEntry e;
    e.uid = std::move(uid);
    e.version = std::move(version);
    e.type = std::move(type);
    e.requirements = std::move(requires_);
    return e;
}

}  // namespace

TEST_CASE("tui decodes pictures and shrinks them")
{
    std::vector<std::uint8_t> rgba;
    for (int i = 0; i < 4 * 2; ++i) {
        const bool red = i % 4 < 2;
        rgba.insert(rgba.end(), { static_cast<std::uint8_t>(red ? 255 : 0), 0, static_cast<std::uint8_t>(red ? 0 : 255), 255 });
    }
    const auto image = tui::decode(png(4, 2, rgba), 256);
    REQUIRE(image);
    CHECK(image->width == 4);
    CHECK(image->height == 2);
    CHECK(image->rgba[0] == 255);
    CHECK(image->rgba[2 * 4 + 2] == 255);

    const auto small = tui::decode(png(4, 2, rgba), 2);
    REQUIRE(small);
    CHECK(small->width == 2);
    CHECK(small->height == 1);
    CHECK(small->rgba[0] == 255);
    CHECK(small->rgba[4 + 2] == 255);

    CHECK_FALSE(tui::decode("not a picture", 64));
}

TEST_CASE("tui draws pictures with half blocks")
{
    tui::Image image{ 1, 2, { 255, 0, 0, 255, 0, 0, 255, 255 } };
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(3), ftxui::Dimension::Fixed(1));
    ftxui::Render(screen, tui::halfBlocks(image, 3, 1));
    CHECK(screen.PixelAt(0, 0).character == "▀");
    CHECK(screen.PixelAt(2, 0).foreground_color == ftxui::Color::RGB(255, 0, 0));
    CHECK(screen.PixelAt(2, 0).background_color == ftxui::Color::RGB(0, 0, 255));
}

TEST_CASE("tui sends kitty pictures as raw RGBA in chunks")
{
    tui::Image tiny{ 2, 1, { 1, 2, 3, 4, 5, 6, 7, 8 } };
    CHECK(tui::kitty::transmit(7, tiny) == "\x1b_Ga=t,f=32,q=2,i=7,s=2,v=1,m=0;AQIDBAUGBwg=\x1b\\");

    tui::Image big{ 64, 64, std::vector<std::uint8_t>(64 * 64 * 4, 0x55) };
    const auto out = tui::kitty::transmit(9, big);
    CHECK(out.starts_with("\x1b_Ga=t,f=32,q=2,i=9,s=64,v=64,m=1;"));
    CHECK(out.find("\x1b_Gm=0;") != std::string::npos);
    CHECK(out.find("o=z") == std::string::npos);
}

TEST_CASE("tui reads version key art from the patch notes")
{
    const auto urls = tui::VersionArt::parseIndex(R"({"version":1,"entries":[
        {"version":"1.21.4","image":{"url":"/images/a.jpg","title":"x"}},
        {"version":"1.20","image":{"url":"https://example.com/b.png"}},
        {"version":"23w01a"},
        {"title":"broken"}]})");
    CHECK(urls.size() == 2);
    CHECK(urls.at("1.21.4") == "https://launchercontent.mojang.com/images/a.jpg");
    CHECK(urls.at("1.20") == "https://example.com/b.png");
    CHECK(tui::VersionArt::parseIndex("not json").empty());
}

TEST_CASE("tui job log updates steps in place")
{
    tui::JobLog log;
    using K = core::JobEvent::Kind;
    log.apply({ K::Step, "download", "Downloading 1 of 3 files" });
    log.apply({ K::Log, "", "Resolved Fabric", core::Level::Warning });
    log.apply({ K::Step, "download", "Downloading 3 of 3 files" });
    log.apply({ K::Progress, "", "", core::Level::Info, 3, 3 });
    REQUIRE(log.lines.size() == 2);
    CHECK(log.lines[0].text == "Downloading 3 of 3 files");
    CHECK(log.lines[1].level == core::Level::Warning);
    CHECK(log.done == 3);
}

TEST_CASE("tui main screen lists instances with details and keys")
{
    auto view = ftxui::Make<tui::MainView>();
    const auto empty = shot("main-empty", view);
    CHECK(empty.find("No instances yet.") != std::string::npos);
    CHECK(empty.find("Enter launch · n new · e edit · k kill · l log · a/o account · q quit · F10 menu") != std::string::npos);

    view->setAccount("Steve");
    view->setRows({ { "1.21.4 Fabric", "1.21.4 Fabric", "1.21.4, Fabric 0.16.9", "1.21.4", "", "2026-12-20 14:03 UTC" },
                    { "1.19.2 Forge", "1.19.2 Forge", "1.19.2, Forge 43.4.0", "1.19.2", "Modded", "never" },
                    { "Vanilla", "Vanilla", "1.20.1", "1.20.1", "", "never" } });
    const auto full = shot("main", view);
    CHECK(full.find("Account: Steve") != std::string::npos);
    CHECK(full.find("1.21.4, Fabric 0.16.9") != std::string::npos);
    CHECK(full.find("Group: Modded") == std::string::npos);
    view->OnEvent(ftxui::Event::ArrowDown);
    CHECK(shot("main-second", view).find("Group: Modded") != std::string::npos);
}

TEST_CASE("tui version picker offers the loaders that have builds")
{
    auto picker = ftxui::Make<tui::VersionPicker>("New instance", true, tui::VersionPicker::Choice{}, [](const auto&) {});
    std::map<std::string, std::vector<meta::VersionEntry>> loaders;
    loaders["net.minecraftforge"] = { entry("net.minecraftforge", "43.4.0", "", { { "net.minecraft", "1.19.2", "" } }) };
    loaders["net.fabricmc.fabric-loader"] = { entry("net.fabricmc.fabric-loader", "0.16.9", "") };
    loaders["net.fabricmc.intermediary"] = { entry("net.fabricmc.intermediary", "1.21.4", ""), entry("net.fabricmc.intermediary", "1.19.2", "") };
    picker->setVersions({ entry("net.minecraft", "24w14a", "snapshot"), entry("net.minecraft", "1.21.4", "release"),
                          entry("net.minecraft", "1.19.2", "release") },
                        loaders);
    auto screen = shot("create", picker);
    CHECK(screen.find("24w14a") == std::string::npos);
    CHECK(screen.find("Fabric") != std::string::npos);
    CHECK(screen.find("Forge ") == std::string::npos);
    picker->OnEvent(ftxui::Event::ArrowDown);
    screen = shot("create-1.19.2", picker);
    CHECK(screen.find("Forge") != std::string::npos);
    picker->OnEvent(ftxui::Event::Tab);
    picker->OnEvent(ftxui::Event::ArrowDown);
    screen = shot("create-forge", picker);
    CHECK(screen.find("1.19.2 Forge") != std::string::npos);  // the default name follows
    picker->OnEvent(ftxui::Event::Tab);
    picker->OnEvent(ftxui::Event::Character("s"));  // typed into the name field, not the snapshot toggle
    CHECK(shot("create-name", picker).find("1.19.2 Forges") != std::string::npos);
}

TEST_CASE("tui resource page shows files with their state")
{
    auto page = ftxui::Make<tui::ResourcePage>(nullptr, content::Kind::Mod);
    content::LocalResource sodium;
    sodium.file = "/x/mods/sodium-fabric-0.6.jar";
    sodium.name = "Sodium";
    sodium.version = "0.6.0";
    content::LocalResource lithium = sodium;
    lithium.file = "/x/mods/lithium.jar.disabled";
    lithium.name = "Lithium";
    lithium.version = "";
    lithium.enabled = false;
    page->setResources({ sodium, lithium });
    const auto screen = shot("mods", page);
    CHECK(screen.find("[x] Sodium") != std::string::npos);
    CHECK(screen.find("0.6.0 · sodium-fabric-0.6.jar") != std::string::npos);
    CHECK(screen.find("[ ] Lithium") != std::string::npos);
}

TEST_CASE("tui global settings and dialogs render")
{
    CHECK(shot("settings", tui::settingsView(nullptr)).find("Maximum memory (MiB)") != std::string::npos);
    CHECK(shot("confirm", tui::confirmView("Delete x", "Really?", [] {})).find("Yes") != std::string::npos);
    CHECK(shot("prompt", tui::promptView("Import", "Path or URL:", "a.mrpack", [](const std::string&) {})).find("a.mrpack") != std::string::npos);
}

TEST_CASE("tui game log follows the end and scrolls")
{
    auto run = std::make_shared<tui::GameRun>();
    run->status = "Running";
    for (int i = 0; i < 100; ++i) {
        run->lines.push_back({ "line " + std::to_string(i), i % 10 == 0 ? core::Level::Error : core::Level::Info });
    }
    auto view = tui::logView("x", "1.21.4 Fabric", run);
    auto screen = shot("log", view);
    CHECK(screen.find("line 99") != std::string::npos);
    CHECK(screen.find("line 0\n") == std::string::npos);
    view->OnEvent(ftxui::Event::Home);
    screen = shot("log-top", view);
    CHECK(screen.find("line 0") != std::string::npos);
    CHECK(screen.find("scrolled") != std::string::npos);
    view->OnEvent(ftxui::Event::End);
    CHECK(shot("log-end", view).find("line 99") != std::string::npos);
}

TEST_CASE("cli colours log levels")
{
    CHECK(cli::levelColour(core::Level::Error) == "\x1b[31m");
    CHECK(cli::levelColour(core::Level::Info).empty());
}
