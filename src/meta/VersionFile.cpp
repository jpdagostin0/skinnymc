// SPDX-License-Identifier: GPL-3.0-only
#include "meta/VersionFile.h"

#include <algorithm>

#include "core/Paths.h"
#include "core/Platform.h"
#include "core/Version.h"
#include "meta/MetaJson.h"

namespace meta {

namespace {

/// Prism's BuildConfig.LIBRARY_BASE: where libraries without a "url" or "downloads" come from.
constexpr const char* libraryBase = "https://libraries.minecraft.net/";

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
}

std::vector<std::string> stringList(const core::Json& root, const char* key)
{
    std::vector<std::string> out;
    if (const auto it = root.find(key); it != root.end() && it->is_array()) {
        for (const auto& entry : *it) {
            if (entry.is_string()) {
                out.push_back(entry.get<std::string>());
            }
        }
    }
    return out;
}

DownloadInfo parseDownloadInfo(const core::Json& object)
{
    return { core::value<std::string>(object, "url"), core::value<std::string>(object, "sha1"),
             core::value<std::int64_t>(object, "size", -1) };
}

core::Result<LibrarySpec> parseLibrary(const core::Json& object, const std::string& what)
{
    if (!object.is_object() || !object.contains("name") || !object["name"].is_string()) {
        return core::fail(what + " contains a library without a name.");
    }
    LibrarySpec out;
    out.name = GradleSpecifier::parse(object["name"].get<std::string>());
    out.repositoryUrl = core::value<std::string>(object, "url");
    out.hint = core::value<std::string>(object, "MMC-hint");
    out.absoluteUrl = core::value<std::string>(object, "MMC-absulute_url");
    if (const auto absolute = core::value<std::string>(object, "MMC-absoluteUrl"); !absolute.empty()) {
        out.absoluteUrl = absolute;
    }
    out.fileName = core::value<std::string>(object, "MMC-filename");
    if (const auto extract = object.find("extract"); extract != object.end() && extract->is_object()) {
        out.extractExcludes = stringList(*extract, "exclude");
    }
    if (const auto natives = object.find("natives"); natives != object.end() && natives->is_object()) {
        for (const auto& [os, classifier] : natives->items()) {
            if (classifier.is_string()) {
                out.natives[os] = classifier.get<std::string>();
            }
        }
    }
    if (const auto rules = object.find("rules"); rules != object.end() && rules->is_array()) {
        for (const auto& rule : *rules) {
            LibrarySpec::Rule parsed;
            parsed.allow = core::value<std::string>(rule, "action") == "allow";
            if (const auto os = rule.find("os"); os != rule.end() && os->is_object() && (*os)["name"].is_string()) {
                parsed.os = (*os)["name"].get<std::string>();
            }
            out.rules.push_back(std::move(parsed));
        }
    }
    if (const auto downloads = object.find("downloads"); downloads != object.end() && downloads->is_object()) {
        out.hasDownloads = true;
        if (const auto artifact = downloads->find("artifact"); artifact != downloads->end() && artifact->is_object()) {
            out.artifact = parseDownloadInfo(*artifact);
        }
        if (const auto classifiers = downloads->find("classifiers"); classifiers != downloads->end() && classifiers->is_object()) {
            for (const auto& [classifier, info] : classifiers->items()) {
                out.classifiers[classifier] = parseDownloadInfo(info);
            }
        }
    }
    return out;
}

core::Result<std::vector<LibrarySpec>> parseLibraries(const core::Json& root, const char* key, const std::string& what)
{
    std::vector<LibrarySpec> out;
    const auto list = root.find(key);
    if (list == root.end() || !list->is_array()) {
        return out;
    }
    for (const auto& entry : *list) {
        auto library = parseLibrary(entry, what);
        if (!library) {
            return core::fail(library.error());
        }
        out.push_back(std::move(*library));
    }
    return out;
}

/// Index of the one library with the same group:artifact:classifier, -1 if none or ambiguous (Prism).
int findLibraryByName(const std::vector<Library>& haystack, const GradleSpecifier& needle)
{
    int found = -1;
    for (std::size_t i = 0; i < haystack.size(); ++i) {
        if (GradleSpecifier::parse(haystack[i].name).matchName(needle)) {
            if (found != -1) {
                return -1;
            }
            found = static_cast<int>(i);
        }
    }
    return found;
}

void applyLibrary(const LibrarySpec& spec, LaunchProfile& profile, const RuntimeContext& context, const std::filesystem::path& instanceDir)
{
    if (!spec.isActive(context)) {
        return;
    }
    auto& list = spec.isNative() ? profile.natives : profile.libraries;
    auto library = spec.resolve(context, instanceDir);
    const int index = findLibraryByName(list, spec.name);
    if (index < 0) {
        list.push_back(std::move(library));
        return;
    }
    // the higher version wins, wherever it comes from
    if (core::Version(spec.name.version) > core::Version(GradleSpecifier::parse(list[index].name).version)) {
        list[index] = std::move(library);
    }
}

}  // namespace

RuntimeContext RuntimeContext::current()
{
    return { core::platform::osName(), core::platform::archName(), core::platform::is64Bit() };
}

bool LibrarySpec::isActive(const RuntimeContext& context) const
{
    bool result = true;
    if (!rules.empty()) {
        bool allowed = false;
        for (const auto& rule : rules) {
            if (!rule.os || context.classifierMatches(*rule.os)) {
                allowed = rule.allow;
            }
        }
        result = allowed;
    }
    if (isNative()) {
        result = result && !compatibleNative(context).empty();
    }
    return result;
}

std::string LibrarySpec::compatibleNative(const RuntimeContext& context) const
{
    auto it = natives.find(context.classifier());
    if (it == natives.end() && context.isLegacyArch()) {
        it = natives.find(context.system);
    }
    return it == natives.end() ? std::string() : it->second;
}

Library LibrarySpec::resolve(const RuntimeContext& context, const std::filesystem::path& instanceDir) const
{
    const std::string arch = context.is64Bit ? "64" : "32";
    Library out;
    out.name = name.serialize();
    out.native = isNative();
    out.extractExclude = extractExcludes;

    std::string nativeClassifier;
    std::string storage;
    if (isNative()) {
        nativeClassifier = compatibleNative(context);
        auto nativeName = name;
        nativeName.classifier = nativeClassifier.empty() ? "INVALID" : nativeClassifier;
        storage = nativeName.toPath(fileName);
    } else {
        storage = name.toPath(fileName);
    }

    if (hasDownloads) {
        const DownloadInfo* info = nullptr;
        if (isNative()) {
            auto classifier = nativeClassifier;
            replaceAll(classifier, "${arch}", arch);
            if (const auto it = classifiers.find(classifier); it != classifiers.end()) {
                info = &it->second;
            }
        } else if (artifact) {
            info = &*artifact;
        }
        if (info) {
            out.url = info->url;
            out.sha1 = info->sha1;
            out.size = info->size;
        }
    } else if (!absoluteUrl.empty()) {
        out.url = absoluteUrl;
    } else if (repositoryUrl.empty()) {
        out.url = libraryBase + storage;
    } else {
        out.url = repositoryUrl + (repositoryUrl.ends_with('/') ? "" : "/") + storage;
    }
    replaceAll(out.url, "${arch}", arch);
    replaceAll(storage, "${arch}", arch);

    if (hint == "local") {
        // the file comes with the instance, in its libraries/ folder, under its bare file name
        out.path = instanceDir / "libraries" / std::filesystem::path(storage).filename();
        out.url.clear();
    } else {
        out.path = core::paths::libraries() / storage;
    }
    return out;
}

core::Result<VersionFile> parseVersionFile(const core::Json& root, const std::string& what)
{
    if (!root.is_object()) {
        return core::fail(what + " is not a JSON object.");
    }
    if (const auto format = root.find("formatVersion"); format != root.end() && format->is_number_integer() && format->get<int>() != 1) {
        return core::fail(what + " has an unsupported format version.");
    }
    VersionFile out;
    out.name = core::value<std::string>(root, "name");
    out.uid = root.contains("uid") ? core::value<std::string>(root, "uid") : core::value<std::string>(root, "fileId");
    out.version = core::value<std::string>(root, "version");
    out.minecraftVersion = core::value<std::string>(root, "id");
    out.mainClass = core::value<std::string>(root, "mainClass");
    out.minecraftArguments = core::value<std::string>(root, "minecraftArguments");
    out.type = core::value<std::string>(root, "type");
    out.appletClass = core::value<std::string>(root, "appletClass");

    if (const auto index = root.find("assetIndex"); index != root.end() && index->is_object()) {
        out.assetIndex = AssetIndex{ core::value<std::string>(*index, "id"), core::value<std::string>(*index, "url"),
                                     core::value<std::string>(*index, "sha1"), core::value<std::int64_t>(*index, "totalSize", -1) };
    } else if (root.contains("assets") && root["assets"].is_string()) {
        out.assetIndex = AssetIndex{ root["assets"].get<std::string>(), {}, {}, -1 };
    }

    if (const auto majors = root.find("compatibleJavaMajors"); majors != root.end() && majors->is_array()) {
        for (const auto& major : *majors) {
            if (major.is_number_integer()) {
                out.compatibleJavaMajors.push_back(major.get<int>());
            }
        }
    }
    out.compatibleJavaName = core::value<std::string>(root, "compatibleJavaName");

    out.tweakers = stringList(root, "+tweakers");
    for (auto& trait : stringList(root, "+traits")) {
        out.traits.insert(std::move(trait));
    }
    out.jvmArgs = stringList(root, "+jvmArgs");

    // "+jarMods" is the deprecated spelling, only read when "jarMods" is absent
    auto jarMods = parseLibraries(root, root.contains("jarMods") ? "jarMods" : "+jarMods", what);
    if (!jarMods) {
        return core::fail(jarMods.error());
    }
    out.jarMods = std::move(*jarMods);

    const bool hasLibs = root.contains("libraries");
    const bool hasPlusLibs = root.contains("+libraries");
    if (hasLibs && hasPlusLibs) {
        out.warnings.push_back(what + " has both '+libraries' and 'libraries'. This is no longer supported.");
    }
    for (const char* key : { "libraries", "+libraries" }) {
        auto libraries = parseLibraries(root, key, what);
        if (!libraries) {
            return core::fail(libraries.error());
        }
        std::ranges::move(*libraries, std::back_inserter(out.libraries));
    }
    auto mavenFiles = parseLibraries(root, "mavenFiles", what);
    if (!mavenFiles) {
        return core::fail(mavenFiles.error());
    }
    out.mavenFiles = std::move(*mavenFiles);

    if (const auto agents = root.find("+agents"); agents != root.end() && agents->is_array()) {
        for (const auto& agent : *agents) {
            auto library = parseLibrary(agent, what);
            if (!library) {
                return core::fail(library.error());
            }
            out.agents.emplace_back(std::move(*library), core::value<std::string>(agent, "argument"));
        }
    }

    if (const auto mainJar = root.find("mainJar"); mainJar != root.end()) {
        auto library = parseLibrary(*mainJar, what);
        if (!library) {
            return core::fail(library.error());
        }
        out.mainJar = std::move(*library);
    } else if (!out.minecraftVersion.empty()) {
        // a Mojang-style file: the client jar is in "downloads"
        LibrarySpec library;
        library.name = GradleSpecifier::parse("com.mojang:minecraft:" + out.minecraftVersion + ":client");
        library.hasDownloads = true;
        if (const auto downloads = root.find("downloads"); downloads != root.end() && downloads->is_object() && downloads->contains("client")) {
            library.artifact = parseDownloadInfo((*downloads)["client"]);
        } else {
            out.problems.push_back("The URL of the main jar of " + what + " is unknown.");
        }
        out.mainJar = std::move(library);
    }

    out.requirements = parseRequires(root, "requires");
    if (const auto mcVersion = core::value<std::string>(root, "mcVersion"); !mcVersion.empty()) {
        const auto at = std::ranges::lower_bound(out.requirements, std::string("net.minecraft"), {}, &Require::uid);
        if (at == out.requirements.end() || at->uid != "net.minecraft") {
            out.requirements.insert(at, Require{ "net.minecraft", mcVersion, {} });
        }
    }
    out.conflicts = parseRequires(root, "conflicts");
    out.isVolatile = core::value<bool>(root, "volatile");

    for (const char* removed : { "tweakers", "-libraries", "-tweakers", "-minecraftArguments", "+minecraftArguments" }) {
        if (root.contains(removed)) {
            out.problems.push_back(what + " contains the unsupported element '" + removed + "'.");
        }
    }
    return out;
}

void applyVersionFile(const VersionFile& file, LaunchProfile& profile, const RuntimeContext& context, const std::filesystem::path& instanceDir)
{
    // Only Minecraft itself sets these; other components can't override them.
    if (file.uid == "net.minecraft") {
        if (!file.version.empty()) {
            profile.minecraftVersion = file.version;
        }
        if (file.assetIndex) {
            profile.assets = *file.assetIndex;
        }
    }
    if (file.mainJar) {
        profile.mainJar = file.mainJar->resolve(context, instanceDir);
    }
    auto applyString = [](const std::string& from, std::string& to) {
        if (!from.empty()) {
            to = from;
        }
    };
    applyString(file.mainClass, profile.mainClass);
    applyString(file.appletClass, profile.appletClass);
    applyString(file.minecraftArguments, profile.minecraftArguments);
    std::ranges::copy(file.jvmArgs, std::back_inserter(profile.jvmArgs));

    // a tweaker named again moves to the end
    std::erase_if(profile.tweakers, [&](const std::string& tweaker) { return std::ranges::contains(file.tweakers, tweaker); });
    std::ranges::copy(file.tweakers, std::back_inserter(profile.tweakers));

    for (const auto& jarMod : file.jarMods) {
        profile.jarMods.push_back(instanceDir / "jarmods" / (jarMod.fileName.empty() ? jarMod.name.fileName() : jarMod.fileName));
    }
    profile.traits.insert(file.traits.begin(), file.traits.end());
    std::ranges::copy(file.compatibleJavaMajors, std::back_inserter(profile.compatibleJavaMajors));
    applyString(file.compatibleJavaName, profile.compatibleJavaName);

    for (const auto& library : file.libraries) {
        applyLibrary(library, profile, context, instanceDir);
    }
    for (const auto& mavenFile : file.mavenFiles) {
        if (mavenFile.isActive(context) && !mavenFile.isNative()) {
            profile.mavenFiles.push_back(mavenFile.resolve(context, instanceDir));
        }
    }
    for (const auto& [library, argument] : file.agents) {
        if (library.isActive(context) && !library.isNative()) {
            profile.agents.push_back({ library.resolve(context, instanceDir), argument });
        }
    }
    std::ranges::copy(file.problems, std::back_inserter(profile.problems));
    std::ranges::copy(file.warnings, std::back_inserter(profile.problems));
}

}  // namespace meta
