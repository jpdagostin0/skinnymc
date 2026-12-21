// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <compare>
#include <string>
#include <vector>

namespace core {

/// Version ordering as Prism Launcher does it (FlexVer, https://git.sleeping.town/exa/FlexVer, plus Prism's
/// space handling for "1.20 Pre-Release 1").
class Version {
   public:
    Version() = default;
    Version(std::string text);  // NOLINT(hicpp-explicit-conversions)

    const std::string& text() const { return m_text; }
    bool empty() const { return m_text.empty(); }

    bool operator==(const Version& other) const { return (*this <=> other) == std::strong_ordering::equal; }
    std::strong_ordering operator<=>(const Version& other) const;

   private:
    struct Section {
        enum class Type { Null, Textual, Numeric, PreRelease };
        Type type = Type::Null;
        std::string value;
        std::strong_ordering operator<=>(const Section& other) const;
    };
    std::string m_text;
    std::vector<Section> m_sections;
};

}  // namespace core
