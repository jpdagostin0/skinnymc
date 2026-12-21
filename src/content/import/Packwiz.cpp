// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cctype>
#include <sstream>

#include <toml++/toml.hpp>

#include "content/import/Planners.h"
#include "core/Hash.h"
#include "meta/Meta.h"
#include "net/Http.h"

namespace content::imports {

namespace {

core::Result<toml::table> parseToml(const std::string& text, const std::string& what)
{
    try {
        return toml::parse(text, std::string(what));
    } catch (const toml::parse_error& error) {
        std::ostringstream message;
        message << "Couldn't read " << what << ": " << error.description() << " (line " << error.source().begin.line << ").";
        return core::fail(message.str());
    }
}

bool isUrl(const std::string& location)
{
    return location.starts_with("https://") || location.starts_with("http://");
}

/// \a relative (a "/"-separated path from a packwiz file) next to the file at \a base.
std::string sibling(const std::string& base, const std::string& relative)
{
    const auto normal = std::filesystem::path(relative).lexically_normal().generic_string();
    if (!isUrl(base)) {
        return (std::filesystem::path(base).parent_path() / normal).lexically_normal().string();
    }
    std::string encoded;
    std::size_t start = 0;
    while (start <= normal.size()) {
        const auto slash = std::min(normal.find('/', start), normal.size());
        encoded += (start == 0 ? "" : "/") + net::urlEncode(std::string_view(normal).substr(start, slash - start));
        start = slash + 1;
    }
    return base.substr(0, base.rfind('/') + 1) + encoded;
}

std::string lower(std::string text)
{
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text;
}

/// Checks \a data against a packwiz hash; formats SkinnyMC can't compute here (murmur2) pass.
bool hashMatches(const std::string& data, const std::string& format, const std::string& expected)
{
    if (expected.empty()) {
        return true;
    }
    std::string actual;
    if (format == "sha1") {
        actual = core::hash::sha1(data);
    } else if (format == "sha256") {
        actual = core::hash::sha256(data);
    } else if (format == "sha512") {
        actual = core::hash::sha512(data);
    } else if (format == "md5") {
        static constexpr char digits[] = "0123456789abcdef";
        for (const unsigned char c : core::hash::md5Raw(data)) {
            actual += digits[c >> 4];
            actual += digits[c & 15];
        }
    } else {
        return true;
    }
    return actual == lower(expected);
}

/// Sets the digest of \a file that \a format names (only those net::downloadAll checks).
void setDigest(PlannedFile& file, const std::string& format, const std::string& hash)
{
    if (format == "sha1") {
        file.sha1 = lower(hash);
    } else if (format == "sha256") {
        file.sha256 = lower(hash);
    } else if (format == "sha512") {
        file.sha512 = lower(hash);
    }
}

core::Result<std::string> fetchChecked(const Fetch& fetch, const std::string& location, const std::string& format, const std::string& hash)
{
    auto text = fetch(location);
    if (!text) {
        return core::fail(std::move(text).error());
    }
    if (!hashMatches(*text, format, hash)) {
        return core::fail("The packwiz file " + location + " doesn't match its hash in the index.");
    }
    return text;
}

/// One .pw.toml: a file to download (or a CurseForge reference) into the metafile's folder.
core::Status addMetafile(Plan& plan, const std::string& path, const std::string& text, core::Job& job)
{
    auto parsed = parseToml(text, path);
    if (!parsed) {
        return core::fail(std::move(parsed).error());
    }
    const auto& meta = *parsed;
    if (meta["side"].value_or(std::string("both")) == "server") {
        return {};
    }
    const auto name = meta["name"].value_or(std::string(path));
    if (meta["option"]["optional"].value_or(false) && !meta["option"]["default"].value_or(false)) {
        job.info("Skipping the optional " + name + ".");
        return {};
    }
    const auto fileName = meta["filename"].value_or(std::string(""));
    const auto folder = std::filesystem::path(path).parent_path().generic_string();
    PlannedFile file;
    file.path = folder.empty() ? fileName : folder + "/" + fileName;
    if (fileName.empty() || fileName.find('/') != std::string::npos || !staysInside(file.path)) {
        return core::fail("The packwiz file " + path + " names a file outside of the instance folder (" + file.path +
                          "). This is a security risk and isn't allowed.");
    }
    const auto& download = meta["download"];
    const auto url = download["url"].value_or(std::string(""));
    if (url.empty()) {
        if (download["mode"].value_or(std::string("")) != "metadata:curseforge") {
            return core::fail("The packwiz file " + path + " has no download URL.");
        }
        const auto& curse = meta["update"]["curseforge"];
        const auto projectId = curse["project-id"].value<std::int64_t>();
        const auto fileId = curse["file-id"].value<std::int64_t>();
        if (!projectId || !fileId) {
            return core::fail("The packwiz file " + path + " has no CurseForge project and file id.");
        }
        plan.curseFiles.push_back({ std::to_string(*projectId), std::to_string(*fileId), true, folder, fileName });
        return {};
    }
    file.urls.push_back(url);
    setDigest(file, download["hash-format"].value_or(std::string("")), download["hash"].value_or(std::string("")));
    plan.files.push_back(std::move(file));
    return {};
}

}  // namespace

core::Result<Plan> planPackwiz(const std::string& packLocation, const Fetch& fetch, core::Job& job)
{
    job.step("import", "Reading the packwiz pack");
    auto packText = fetch(packLocation);
    if (!packText) {
        return core::fail(std::move(packText).error());
    }
    auto pack = parseToml(*packText, "pack.toml");
    if (!pack) {
        return core::fail(std::move(pack).error());
    }

    Plan plan;
    plan.type = PackType::Packwiz;
    plan.name = (*pack)["name"].value_or(std::string("packwiz pack"));
    plan.version = (*pack)["version"].value_or(std::string(""));

    const auto minecraft = (*pack)["versions"]["minecraft"].value_or(std::string(""));
    if (minecraft.empty()) {
        return core::fail("The packwiz pack doesn't say which Minecraft version it needs.");
    }
    plan.components.emplace_back("net.minecraft", minecraft);
    if (const auto* versions = (*pack)["versions"].as_table()) {
        for (const auto& loader : meta::loaders()) {
            if (const auto version = (*versions)[loader.platformName].value<std::string>()) {
                plan.components.emplace_back(loader.uid, *version);
            }
        }
    }

    const auto indexPath = (*pack)["index"]["file"].value_or(std::string(""));
    if (indexPath.empty() || !staysInside(indexPath)) {
        return core::fail("The packwiz pack has no valid index file.");
    }
    const auto indexLocation = sibling(packLocation, indexPath);
    auto indexText = fetchChecked(fetch, indexLocation, (*pack)["index"]["hash-format"].value_or(std::string("")),
                                  (*pack)["index"]["hash"].value_or(std::string("")));
    if (!indexText) {
        return core::fail(std::move(indexText).error());
    }
    auto index = parseToml(*indexText, indexPath);
    if (!index) {
        return core::fail(std::move(index).error());
    }
    const auto indexFormat = (*index)["hash-format"].value_or(std::string("sha256"));
    const auto* entries = (*index)["files"].as_array();
    const auto count = entries == nullptr ? std::size_t(0) : entries->size();
    for (std::size_t i = 0; i < count; ++i) {
        const auto& entry = *(*entries)[i].as_table();
        if (job.cancelled()) {
            return core::fail("Cancelled.");
        }
        job.step("import", "Reading the packwiz index " + std::to_string(i + 1) + " of " + std::to_string(count));
        job.progress(static_cast<std::int64_t>(i), static_cast<std::int64_t>(count));
        const auto path = entry["file"].value_or(std::string(""));
        if (!staysInside(path)) {
            return core::fail("The packwiz index lists a file outside of the instance folder (" + path +
                              "). This is a security risk and isn't allowed.");
        }
        const auto format = entry["hash-format"].value_or(std::string(indexFormat));
        const auto hash = entry["hash"].value_or(std::string(""));
        const auto location = sibling(indexLocation, path);
        if (entry["metafile"].value_or(false)) {
            auto text = fetchChecked(fetch, location, format, hash);
            if (!text) {
                return core::fail(std::move(text).error());
            }
            SKINNY_TRY(addMetafile(plan, path, *text, job));
            continue;
        }
        PlannedFile file;
        file.path = entry["alias"].value_or(std::string(path));
        if (!staysInside(file.path)) {
            return core::fail("The packwiz index renames a file outside of the instance folder (" + file.path +
                              "). This is a security risk and isn't allowed.");
        }
        file.urls.push_back(location);
        setDigest(file, format, hash);
        plan.files.push_back(std::move(file));
    }
    return plan;
}

}  // namespace content::imports
