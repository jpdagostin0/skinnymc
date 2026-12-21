// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <ftxui/dom/elements.hpp>

/// Pictures in the terminal: the kitty graphics protocol where the terminal speaks it (kitty, Ghostty, WezTerm),
/// otherwise coloured half blocks, which any colour terminal can show.
namespace TerminalImage {

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

/// Decode a PNG or JPEG and shrink it to at most \a maxSize pixels on its longer side.
std::optional<Image> decode(const QByteArray& data, int maxSize);

/// Whether pictures can be sent to this terminal with the kitty graphics protocol.
/// SKINNYMC_IMAGES=0 turns this off, SKINNYMC_IMAGES=kitty forces it on.
bool kittySupported();

/// Width / height of one terminal cell in pixels (2.0 if the terminal doesn't say).
double cellAspect();

/// Escape sequences for the kitty graphics protocol. Responses are suppressed (q=2) so they don't reach the input.
std::string kittyTransmit(std::uint32_t id, const Image& image);
std::string kittyPlace(std::uint32_t id, int column, int row, int columns, int rows);
std::string kittyRemovePlacements();
std::string kittyFree();

/// The picture drawn with "▀" cells: each cell shows two pixels, its foreground on top and its background below.
ftxui::Element halfBlocks(const Image& image, int columns, int rows);

}  // namespace TerminalImage
