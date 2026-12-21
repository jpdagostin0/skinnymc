// SPDX-License-Identifier: GPL-3.0-only
#include "tui/TerminalImage.h"

#include <QtGlobal>

#include <algorithm>
#include <cstdlib>
#include <string_view>

#ifdef Q_OS_UNIX
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include <stb_image.h>

namespace TerminalImage {

namespace {

/// Box-filter \a in down to \a width x \a height.
Image shrink(const Image& in, int width, int height)
{
    Image out{ width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width) * height * 4) };
    for (int y = 0; y < height; ++y) {
        const int y0 = y * in.height / height;
        const int y1 = std::max(y0 + 1, (y + 1) * in.height / height);
        for (int x = 0; x < width; ++x) {
            const int x0 = x * in.width / width;
            const int x1 = std::max(x0 + 1, (x + 1) * in.width / width);
            unsigned sum[4] = {};
            for (int sy = y0; sy < y1; ++sy) {
                const auto* row = &in.rgba[(static_cast<std::size_t>(sy) * in.width + x0) * 4];
                for (int sx = x0; sx < x1; ++sx, row += 4) {
                    for (int c = 0; c < 4; ++c) {
                        sum[c] += row[c];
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

bool envContains(const char* name, std::string_view needle)
{
    const char* value = std::getenv(name);
    return value && std::string_view(value).find(needle) != std::string_view::npos;
}

}  // namespace

std::optional<Image> decode(const QByteArray& data, int maxSize)
{
    int width = 0;
    int height = 0;
    int channels = 0;
    auto* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(data.constData()), static_cast<int>(data.size()), &width,
                                         &height, &channels, 4);
    if (!pixels) {
        return std::nullopt;
    }
    Image image{ width, height, std::vector<std::uint8_t>(pixels, pixels + static_cast<std::size_t>(width) * height * 4) };
    stbi_image_free(pixels);

    const int longer = std::max(width, height);
    if (longer > maxSize) {
        image = shrink(image, std::max(1, width * maxSize / longer), std::max(1, height * maxSize / longer));
    }
    return image;
}

bool kittySupported()
{
    if (const char* forced = std::getenv("SKINNYMC_IMAGES")) {
        return std::string_view(forced) == "kitty";
    }
    // tmux and screen don't pass the protocol through
    if (std::getenv("TMUX") || envContains("TERM", "screen") || envContains("TERM", "tmux")) {
        return false;
    }
    return std::getenv("KITTY_WINDOW_ID") || std::getenv("GHOSTTY_RESOURCES_DIR") || envContains("TERM", "kitty") ||
           envContains("TERM", "ghostty") || envContains("TERM_PROGRAM", "ghostty") || envContains("TERM_PROGRAM", "WezTerm");
}

double cellAspect()
{
#ifdef Q_OS_UNIX
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col && size.ws_row && size.ws_xpixel && size.ws_ypixel) {
        const double cellWidth = static_cast<double>(size.ws_xpixel) / size.ws_col;
        const double cellHeight = static_cast<double>(size.ws_ypixel) / size.ws_row;
        return cellHeight / cellWidth;
    }
#endif
    return 2.0;
}

std::string kittyTransmit(std::uint32_t id, const Image& image)
{
    // qCompress prefixes the zlib stream with its 4-byte length, which the protocol doesn't want
    const QByteArray raw = QByteArray::fromRawData(reinterpret_cast<const char*>(image.rgba.data()), static_cast<qsizetype>(image.rgba.size()));
    const QByteArray encoded = qCompress(raw).mid(4).toBase64();

    constexpr qsizetype s_chunk = 4096;
    std::string out;
    for (qsizetype offset = 0; offset < encoded.size(); offset += s_chunk) {
        const bool last = offset + s_chunk >= encoded.size();
        const std::string_view chunk(encoded.constData() + offset, static_cast<std::size_t>(std::min(s_chunk, encoded.size() - offset)));
        std::string control;
        if (offset == 0) {
            control = "a=t,f=32,o=z,q=2,i=" + std::to_string(id) + ",s=" + std::to_string(image.width) + ",v=" + std::to_string(image.height) + ",";
        }
        control += last ? "m=0" : "m=1";
        out += escape(control, chunk);
    }
    return out;
}

std::string kittyPlace(std::uint32_t id, int column, int row, int columns, int rows)
{
    // save the cursor, move to the cell (1-based), place without moving the cursor, restore
    return "\x1b" "7\x1b[" + std::to_string(row + 1) + ";" + std::to_string(column + 1) + "H" +
           escape("a=p,q=2,C=1,p=1,i=" + std::to_string(id) + ",c=" + std::to_string(columns) + ",r=" + std::to_string(rows)) + "\x1b" "8";
}

std::string kittyRemovePlacements()
{
    return escape("a=d,d=a,q=2");
}

std::string kittyFree()
{
    return escape("a=d,d=A,q=2");
}

ftxui::Element halfBlocks(const Image& image, int columns, int rows)
{
    const Image small = shrink(image, columns, rows * 2);
    auto pixel = [&](int x, int y) {
        const auto* px = &small.rgba[(static_cast<std::size_t>(y) * small.width + x) * 4];
        return ftxui::Color::RGB(px[0], px[1], px[2]);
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

}  // namespace TerminalImage
