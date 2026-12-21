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

#include <QSet>

#include <Tui/ZWindow.h>

#include <webp/decode.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_GIF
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
    if (!data.empty()) {
        std::fwrite(data.data(), 1, data.size(), stdout);
        std::fflush(stdout);
    }
}

}  // namespace

std::optional<Image> decode(const QByteArray& data, int maxSize)
{
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(data.constData());
    int width = 0;
    int height = 0;
    Image image;
    if (auto* pixels = WebPDecodeRGBA(bytes, static_cast<std::size_t>(data.size()), &width, &height)) {
        image = { width, height, std::vector<std::uint8_t>(pixels, pixels + static_cast<std::size_t>(width) * height * 4) };
        WebPFree(pixels);
    } else if (int channels = 0; auto* pixels = stbi_load_from_memory(bytes, static_cast<int>(data.size()), &width, &height, &channels, 4)) {
        image = { width, height, std::vector<std::uint8_t>(pixels, pixels + static_cast<std::size_t>(width) * height * 4) };
        stbi_image_free(pixels);
    } else {
        return std::nullopt;
    }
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

bool enabled()
{
    const char* setting = std::getenv("SKINNYMC_IMAGES");
    return !setting || std::string_view(setting) != "0";
}

bool kitty()
{
    static const bool s_kitty = [] {
        if (const char* forced = std::getenv("SKINNYMC_IMAGES")) {
            return std::string_view(forced) == "kitty";
        }
        // tmux and screen don't pass the protocol through
        if (std::getenv("TMUX") || envContains("TERM", "screen") || envContains("TERM", "tmux")) {
            return false;
        }
        return std::getenv("KITTY_WINDOW_ID") || std::getenv("GHOSTTY_RESOURCES_DIR") || envContains("TERM", "kitty") ||
               envContains("TERM", "ghostty") || envContains("TERM_PROGRAM", "ghostty") || envContains("TERM_PROGRAM", "WezTerm");
    }();
    return s_kitty;
}

void paintBlocks(Tui::ZPainter* painter, const Image& image, QRect cells)
{
    const Image small = shrink(image, cells.width(), cells.height() * 2);
    auto pixel = [&small](int x, int y) {
        const auto* px = &small.rgba[(static_cast<std::size_t>(y) * small.width + x) * 4];
        return Tui::ZColor(px[0], px[1], px[2]);
    };
    for (int y = 0; y < cells.height(); ++y) {
        for (int x = 0; x < cells.width(); ++x) {
            painter->writeWithColors(cells.x() + x, cells.y() + y, QStringLiteral("▀"), pixel(x, y * 2), pixel(x, y * 2 + 1));
        }
    }
}

}  // namespace TerminalImage

using namespace TerminalImage;

namespace {
QSet<std::uint32_t> s_sent;  // pictures the terminal already has
std::uint32_t s_nextPlacement = 1;
}  // namespace

KittyLayer::KittyLayer(Tui::ZWidget* owner) : QObject(owner), m_owner(owner) {}

KittyLayer::~KittyLayer()
{
    m_wanted.clear();
    sync();
}

void KittyLayer::clear()
{
    m_wanted.clear();
    if (!m_connected && m_owner->terminal()) {
        // the pictures go over the cells after the frame is written
        connect(m_owner->terminal(), &Tui::ZTerminal::afterRendering, this, &KittyLayer::sync);
        m_connected = true;
    }
}

void KittyLayer::add(const Picture* picture, QRect cells)
{
    m_wanted.push_back({ picture, QRect(m_owner->mapToTerminal(cells.topLeft()), cells.size()), 0 });
}

void KittyLayer::sync()
{
    // hidden while another window (a dialog, the menu) has the focus: the pictures would cover it
    std::vector<Placement> wanted;
    auto* terminal = m_owner->terminal();
    auto* focus = terminal ? terminal->focusWidget() : nullptr;
    Tui::ZWidget* window = m_owner;
    while (window && !qobject_cast<Tui::ZWindow*>(window)) {
        window = window->parentWidget();
    }
    if (m_owner->isVisible() && focus && window && (window == focus || window->isAncestorOf(focus))) {
        wanted = m_wanted;
    }
    std::string out;
    for (const auto& placed : m_placed) {
        if (std::ranges::find(wanted, placed) == wanted.end()) {
            out += escape("a=d,d=i,q=2,i=" + std::to_string(placed.picture->id) + ",p=" + std::to_string(placed.placementId));
        }
    }
    for (auto& want : wanted) {
        if (const auto it = std::ranges::find(m_placed, want); it != m_placed.end()) {
            want.placementId = it->placementId;
            continue;
        }
        if (!s_sent.contains(want.picture->id)) {
            out += kittyTransmit(want.picture->id, want.picture->image);
            s_sent.insert(want.picture->id);
        }
        want.placementId = s_nextPlacement++;
        // save the cursor, move to the cell (1-based), place without moving the cursor, restore
        out += "\x1b" "7\x1b[" + std::to_string(want.rect.y() + 1) + ";" + std::to_string(want.rect.x() + 1) + "H" +
               escape("a=p,q=2,C=1,i=" + std::to_string(want.picture->id) + ",p=" + std::to_string(want.placementId) +
                      ",c=" + std::to_string(want.rect.width()) + ",r=" + std::to_string(want.rect.height())) +
               "\x1b" "8";
    }
    m_placed = std::move(wanted);
    writeOut(out);
}

ImageView::ImageView(Tui::ZWidget* parent) : Tui::ZWidget(parent), m_layer(new KittyLayer(this))
{
    setSizePolicyH(Tui::SizePolicy::Fixed);
    setSizePolicyV(Tui::SizePolicy::Fixed);
}

void ImageView::setPicture(const Picture* picture, const QString& note)
{
    m_picture = picture;
    m_note = note;
    update();
}

void ImageView::paintEvent(Tui::ZPaintEvent* event)
{
    auto* painter = event->painter();
    const auto fg = getColor(TUISYM_LITERAL("control.fg"));
    const auto bg = getColor(TUISYM_LITERAL("control.bg"));
    painter->clear(fg, bg);
    m_layer->clear();
    const QRect cells(0, 0, geometry().width(), geometry().height());
    if (!m_picture || !enabled()) {
        painter->writeWithColors(std::max(0, (cells.width() - static_cast<int>(m_note.size())) / 2), cells.height() / 2, m_note, fg, bg);
    } else if (kitty()) {
        m_layer->add(m_picture, cells);
    } else {
        paintBlocks(painter, m_picture->image, cells);
    }
}
