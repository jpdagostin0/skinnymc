// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Kitty.h"

#include <algorithm>
#include <iostream>
#include <mutex>
#include <set>
#include <vector>

#include <ftxui/dom/node.hpp>
#include <ftxui/dom/requirement.hpp>
#include <ftxui/screen/screen.hpp>

#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/coding.h>

namespace tui {

namespace {

struct Placement {
    std::uint32_t pictureId = 0;
    const Picture* picture = nullptr;
    int x = 0;
    int y = 0;
    int columns = 0;
    int rows = 0;
    std::uint32_t placementId = 0;
    bool same(const Placement& other) const
    {
        return pictureId == other.pictureId && x == other.x && y == other.y && columns == other.columns && rows == other.rows;
    }
};

// only touched on the UI thread
std::vector<Placement> s_wanted;
std::vector<Placement> s_placed;
std::set<std::uint32_t> s_sent;
std::uint32_t s_nextPlacement = 1;

std::string escape(std::string_view control, std::string_view payload = {})
{
    std::string out = "\x1b_G";
    out += control;
    if (!payload.empty()) {
        out += ';';
        out += payload;
    }
    out += "\x1b\\";
    return out;
}

/// Reserves the cells of a kitty picture and remembers where they ended up on the screen.
class KittyNode : public ftxui::Node {
   public:
    KittyNode(const Picture* picture, int columns, int rows) : m_picture(picture), m_columns(columns), m_rows(rows) {}

    void ComputeRequirement() override
    {
        requirement_ = {};
        requirement_.min_x = m_columns;
        requirement_.min_y = m_rows;
    }

    void Render(ftxui::Screen& screen) override
    {
        // a placement cut off by the screen edge or a scrolling frame would draw outside its area
        if (box_.x_max - box_.x_min + 1 < m_columns || box_.y_max - box_.y_min + 1 < m_rows || box_.x_max >= screen.dimx() ||
            box_.y_max >= screen.dimy()) {
            return;
        }
        s_wanted.push_back({ m_picture->id, m_picture, box_.x_min, box_.y_min, m_columns, m_rows, 0 });
    }

   private:
    const Picture* m_picture;
    int m_columns;
    int m_rows;
};

ftxui::Element note(const std::string& text, int columns, int rows)
{
    return ftxui::text(text) | ftxui::dim | ftxui::center | ftxui::size(ftxui::WIDTH, ftxui::EQUAL, columns) |
           ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, rows);
}

}  // namespace

ftxui::Element pictureView(const Picture* picture, int columns, int rows, const std::string& text)
{
    if (!picture || !imagesEnabled()) {
        return note(text, columns, rows);
    }
    if (kittyGraphics()) {
        return std::make_shared<KittyNode>(picture, columns, rows);
    }
    return halfBlocks(picture->image, columns, rows);
}

namespace kitty {

std::string transmit(std::uint32_t id, const Image& image)
{
    // base64 grows by 4/3; NoNl leaves out the line breaks the protocol doesn't allow
    std::string encoded(image.rgba.size() * 4 / 3 + 8, '\0');
    word32 length = static_cast<word32>(encoded.size());
    if (Base64_Encode_NoNl(image.rgba.data(), static_cast<word32>(image.rgba.size()), reinterpret_cast<byte*>(encoded.data()), &length) != 0) {
        return {};
    }
    encoded.resize(length);
    constexpr std::size_t s_chunk = 4096;
    std::string out;
    for (std::size_t offset = 0; offset < encoded.size(); offset += s_chunk) {
        std::string control;
        if (offset == 0) {
            control = "a=t,f=32,q=2,i=" + std::to_string(id) + ",s=" + std::to_string(image.width) + ",v=" + std::to_string(image.height) + ",";
        }
        control += offset + s_chunk >= encoded.size() ? "m=0" : "m=1";
        out += escape(control, std::string_view(encoded).substr(offset, s_chunk));
    }
    return out;
}

void beginFrame()
{
    s_wanted.clear();
}

void endFrame()
{
    if (!kittyGraphics()) {
        return;
    }
    std::string out;
    for (const auto& placed : s_placed) {
        if (std::ranges::none_of(s_wanted, [&](const Placement& want) { return want.same(placed); })) {
            out += escape("a=d,d=i,q=2,i=" + std::to_string(placed.pictureId) + ",p=" + std::to_string(placed.placementId));
        }
    }
    for (auto& want : s_wanted) {
        if (const auto it = std::ranges::find_if(s_placed, [&](const Placement& placed) { return placed.same(want); }); it != s_placed.end()) {
            want.placementId = it->placementId;
            continue;
        }
        if (!s_sent.contains(want.pictureId)) {
            out += transmit(want.pictureId, want.picture->image);
            s_sent.insert(want.pictureId);
        }
        want.placementId = s_nextPlacement++;
        // save the cursor, move to the cell (1-based), place without moving the cursor, restore
        out += "\x1b" "7\x1b[" + std::to_string(want.y + 1) + ";" + std::to_string(want.x + 1) + "H" +
               escape("a=p,q=2,C=1,i=" + std::to_string(want.pictureId) + ",p=" + std::to_string(want.placementId) +
                      ",c=" + std::to_string(want.columns) + ",r=" + std::to_string(want.rows)) +
               "\x1b" "8";
    }
    s_placed = s_wanted;
    if (!out.empty()) {
        std::cout << out << std::flush;
    }
}

void clearAll()
{
    if (kittyGraphics() && !s_sent.empty()) {
        std::cout << escape("a=d,d=A,q=2") << std::flush;
    }
    s_placed.clear();
    s_sent.clear();
}

}  // namespace kitty

}  // namespace tui
