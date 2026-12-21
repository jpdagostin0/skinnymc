// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>

#include "core/Result.h"

namespace core {

/// An INI file as QSettings (IniFormat) reads and writes it, as Prism Launcher stores instance.cfg and its main
/// config: keys of [General] have no prefix, keys of other sections are "section/key". Values are decoded
/// strings; a comma-separated list value reads as its items joined with ", ". Saving writes sorted keys like
/// QSettings and keeps every key, also ones this program doesn't know.
class Ini {
   public:
    static Result<Ini> load(const std::filesystem::path& file);  ///< a missing file gives an empty Ini
    static Ini parse(std::string_view text);
    Status save(const std::filesystem::path& file) const;  ///< atomic (temp file + rename)
    std::string serialize() const;

    std::optional<std::string> get(const std::string& key) const;
    std::string get(const std::string& key, std::string fallback) const;
    void set(const std::string& key, std::string value);
    void remove(const std::string& key);
    const std::map<std::string, std::string>& values() const { return m_values; }

   private:
    std::map<std::string, std::string> m_values;
};

}  // namespace core
