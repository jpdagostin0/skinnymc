// SPDX-License-Identifier: GPL-3.0-only
#include "tui/Image.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include <webp/decode.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include <stb_image.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace tui {

namespace {

bool envContains(const char* name, std::string_view needle)
{
    const char* value = std::getenv(name);
    return value && std::string_view(value).find(needle) != std::string_view::npos;
}

}  // namespace

Image resize(const Image& in, int width, int height)
{
    Image out{ width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width) * height * 4) };
    if (in.width <= 0 || in.height <= 0) {
        return out;
    }
    for (int y = 0; y < height; ++y) {
        const int y0 = y * in.height / height;
        const int y1 = std::max(y0 + 1, (y + 1) * in.height / height);
        for (int x = 0; x < width; ++x) {
            const int x0 = x * in.width / width;
            const int x1 = std::max(x0 + 1, (x + 1) * in.width / width);
            unsigned sum[4] = {};
            for (int sy = y0; sy < y1; ++sy) {
                const auto* px = &in.rgba[(static_cast<std::size_t>(sy) * in.width + x0) * 4];
                for (int sx = x0; sx < x1; ++sx, px += 4) {
                    for (int c = 0; c < 4; ++c) {
                        sum[c] += px[c];
                    }
                }
            }
            const unsigned count = static_cast<unsigned>((y1 - y0) * (x1 - x0));
            auto* px = &out.rgba[(static_cast<std::size_t>(y) * width + x) * 4];
            for (int c = 0; c < 4; ++c) {
                px[c] = static_cast<std::uint8_t>(sum[c] / count);
            }
        }
    }
    return out;
}

std::optional<Image> decode(std::string_view data, int maxSize)
{
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(data.data());
    int width = 0;
    int height = 0;
    Image image;
    if (auto* pixels = WebPDecodeRGBA(bytes, data.size(), &width, &height)) {
        image = { width, height, std::vector<std::uint8_t>(pixels, pixels + static_cast<std::size_t>(width) * height * 4) };
        WebPFree(pixels);
    } else if (int channels = 0; auto* pixels = stbi_load_from_memory(bytes, static_cast<int>(data.size()), &width, &height, &channels, 4)) {
        image = { width, height, std::vector<std::uint8_t>(pixels, pixels + static_cast<std::size_t>(width) * height * 4) };
        stbi_image_free(pixels);
    } else {
        return std::nullopt;
    }
    if (const int longer = std::max(width, height); longer > maxSize) {
        image = resize(image, std::max(1, width * maxSize / longer), std::max(1, height * maxSize / longer));
    }
    return image;
}

bool imagesEnabled()
{
    const char* setting = std::getenv("SKINNYMC_IMAGES");
    return !setting || std::string_view(setting) != "0";
}

bool kittyGraphics()
{
    static const bool s_kitty = [] {
        if (const char* forced = std::getenv("SKINNYMC_IMAGES")) {
            return std::string_view(forced) == "kitty";
        }
        if (std::getenv("TMUX") || envContains("TERM", "screen") || envContains("TERM", "tmux")) {
            return false;
        }
        return std::getenv("KITTY_WINDOW_ID") || std::getenv("GHOSTTY_RESOURCES_DIR") || envContains("TERM", "kitty") ||
               envContains("TERM", "ghostty") || envContains("TERM_PROGRAM", "ghostty") || envContains("TERM_PROGRAM", "WezTerm");
    }();
    return s_kitty;
}

ftxui::Element halfBlocks(const Image& image, int columns, int rows)
{
    // transparent pixels are blended onto black so logos with alpha stay readable on dark terminals
    const Image small = resize(image, columns, rows * 2);
    auto pixel = [&small](int x, int y) {
        const auto* px = &small.rgba[(static_cast<std::size_t>(y) * small.width + x) * 4];
        const unsigned alpha = px[3];
        return ftxui::Color::RGB(static_cast<std::uint8_t>(px[0] * alpha / 255), static_cast<std::uint8_t>(px[1] * alpha / 255),
                                 static_cast<std::uint8_t>(px[2] * alpha / 255));
    };
    ftxui::Elements lines;
    for (int y = 0; y < rows; ++y) {
        ftxui::Elements cells;
        for (int x = 0; x < columns; ++x) {
            cells.push_back(ftxui::text("▀") | ftxui::color(pixel(x, y * 2)) | ftxui::bgcolor(pixel(x, y * 2 + 1)));
        }
        lines.push_back(ftxui::hbox(std::move(cells)));
    }
    return ftxui::vbox(std::move(lines));
}

}  // namespace tui
