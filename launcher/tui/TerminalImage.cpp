// SPDX-License-Identifier: GPL-3.0-only
#include "tui/TerminalImage.h"

#include <Tui/ZPainter.h>
#include <Tui/ZSymbol.h>
#include <Tui/ZTerminal.h>

#include <QtGlobal>

#include <algorithm>
#include <cstdio>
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

double cellAspect()
{
#ifdef Q_OS_UNIX
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col && size.ws_row && size.ws_xpixel && size.ws_ypixel) {
        return (static_cast<double>(size.ws_ypixel) / size.ws_row) / (static_cast<double>(size.ws_xpixel) / size.ws_col);
    }
#endif
    return 2.0;
}

}  // namespace TerminalImage

using namespace TerminalImage;

namespace {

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

/// Sends RGBA pixels, zlib-compressed and base64-encoded in chunks. q=2 keeps the terminal's replies out of the input.
std::string kittyTransmit(std::uint32_t id, const Image& image)
{
    // qCompress prefixes the zlib stream with its 4-byte length, which the protocol doesn't want
    const QByteArray raw = QByteArray::fromRawData(reinterpret_cast<const char*>(image.rgba.data()), static_cast<qsizetype>(image.rgba.size()));
    const QByteArray encoded = qCompress(raw).mid(4).toBase64();
    constexpr qsizetype s_chunk = 4096;
    std::string out;
    for (qsizetype offset = 0; offset < encoded.size(); offset += s_chunk) {
        std::string control;
        if (offset == 0) {
            control = "a=t,f=32,o=z,q=2,i=" + std::to_string(id) + ",s=" + std::to_string(image.width) + ",v=" + std::to_string(image.height) + ",";
        }
        control += offset + s_chunk >= encoded.size() ? "m=0" : "m=1";
        out += escape(control, std::string_view(encoded.constData() + offset, static_cast<std::size_t>(std::min(s_chunk, encoded.size() - offset))));
    }
    return out;
}

void writeOut(const std::string& data)
{
    std::fwrite(data.data(), 1, data.size(), stdout);
    std::fflush(stdout);
}

}  // namespace

ImageView::ImageView(Tui::ZWidget* parent) : Tui::ZWidget(parent), m_kitty(kittySupported())
{
    setSizePolicyH(Tui::SizePolicy::Fixed);
    setSizePolicyV(Tui::SizePolicy::Fixed);
}

ImageView::~ImageView()
{
    if (!m_sent.empty()) {
        writeOut(escape("a=d,d=A,q=2"));  // removes the placement and frees the pictures
    }
}

void ImageView::setImage(const Image* image, std::uint32_t id, const QString& note)
{
    m_image = image;
    m_id = id;
    m_note = note;
    update();
}

void ImageView::paintEvent(Tui::ZPaintEvent* event)
{
    auto* painter = event->painter();
    const auto fg = getColor(TUISYM_LITERAL("control.fg"));
    const auto bg = getColor(TUISYM_LITERAL("control.bg"));
    painter->clear(fg, bg);
    const int columns = geometry().width();
    const int rows = geometry().height();
    const char* setting = std::getenv("SKINNYMC_IMAGES");
    if (!m_image || (setting && std::string_view(setting) == "0")) {
        painter->writeWithColors(std::max(0, (columns - static_cast<int>(m_note.size())) / 2), rows / 2, m_note, fg, bg);
        return;
    }
    if (m_kitty) {
        if (!m_connected && terminal()) {
            // the picture goes over the cells after the frame is written
            connect(terminal(), &Tui::ZTerminal::afterRendering, this, [this] { place(); });
            m_connected = true;
        }
        return;
    }
    const Image small = shrink(*m_image, columns, rows * 2);
    auto pixel = [&small](int x, int y) {
        const auto* px = &small.rgba[(static_cast<std::size_t>(y) * small.width + x) * 4];
        return Tui::ZColor(px[0], px[1], px[2]);
    };
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            painter->writeWithColors(x, y, QStringLiteral("▀"), pixel(x, y * 2), pixel(x, y * 2 + 1));
        }
    }
}

void ImageView::place()
{
    const bool shown = m_image && isVisible();
    const QRect target = shown ? QRect(mapToTerminal({ 0, 0 }), geometry().size()) : QRect();
    if (target == m_placed && m_id == m_placedId) {
        return;
    }
    std::string out = escape("a=d,d=a,q=2");  // remove the old placement
    if (shown) {
        if (std::ranges::find(m_sent, m_id) == m_sent.end()) {
            out += kittyTransmit(m_id, *m_image);
            m_sent.push_back(m_id);
        }
        // save the cursor, move to the cell (1-based), place without moving the cursor, restore
        out += "\x1b" "7\x1b[" + std::to_string(target.y() + 1) + ";" + std::to_string(target.x() + 1) + "H" +
               escape("a=p,q=2,C=1,p=1,i=" + std::to_string(m_id) + ",c=" + std::to_string(target.width()) + ",r=" + std::to_string(target.height())) +
               "\x1b" "8";
    }
    m_placed = target;
    m_placedId = m_id;
    writeOut(out);
}
