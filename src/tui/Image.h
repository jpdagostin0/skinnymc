// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include <ftxui/dom/elements.hpp>

namespace tui {

/// Decoded RGBA pixels.
struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

/// A decoded picture with the id the terminal knows it by (kitty graphics protocol).
struct Picture {
    std::uint32_t id = 0;
    Image image;
};

/// Decodes a PNG, JPEG, GIF or WebP and shrinks it to at most \a maxSize pixels on its longer side.
std::optional<Image> decode(std::string_view data, int maxSize);

/// Box-filters \a in down (or up) to \a width x \a height.
Image resize(const Image& in, int width, int height);

/// Whether pictures are shown at all (SKINNYMC_IMAGES=0 turns them off).
bool imagesEnabled();

/// Whether pictures go through the kitty graphics protocol (kitty, Ghostty, WezTerm; SKINNYMC_IMAGES=kitty forces
/// it; never inside tmux or screen, which don't pass it through). Otherwise they are drawn with half blocks.
bool kittyGraphics();

/// \a image drawn with "▀" cells: each cell shows two pixels, its foreground on top and its background below.
ftxui::Element halfBlocks(const Image& image, int columns, int rows);

}  // namespace tui
