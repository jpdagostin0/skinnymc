// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <string>

#include <ftxui/dom/elements.hpp>

#include "tui/Image.h"

namespace tui {

/// A picture of \a columns x \a rows cells: through the kitty graphics protocol or with half blocks (see
/// kittyGraphics()); \a note centred in its place while \a picture is null or pictures are off.
ftxui::Element pictureView(const Picture* picture, int columns, int rows, const std::string& note = {});

namespace kitty {

/// Sends RGBA pixels (f=32), base64-encoded in 4096-byte chunks; q=2 keeps the terminal's replies out of the input.
std::string transmit(std::uint32_t id, const Image& image);
/// Frame bookkeeping: placements made while rendering a frame are compared with the ones on the terminal after
/// it is written; pictures that left the screen (or a view that covers them) are removed, new ones placed.
void beginFrame();
void endFrame();
/// Removes every placement and frees the pictures (on exit).
void clearAll();

}  // namespace kitty

}  // namespace tui
