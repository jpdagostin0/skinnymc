// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <QByteArray>
#include <QRect>

#include <Tui/ZWidget.h>

namespace TerminalImage {

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

/// Decode a PNG or JPEG and shrink it to at most \a maxSize pixels on its longer side.
std::optional<Image> decode(const QByteArray& data, int maxSize);

/// Width / height of one terminal cell in pixels (2.0 if the terminal doesn't say).
double cellAspect();

}  // namespace TerminalImage

/// Shows a picture: with the kitty graphics protocol where the terminal speaks it (kitty, Ghostty, WezTerm),
/// otherwise drawn with "▀" cells (two pixels per cell). SKINNYMC_IMAGES=0 turns pictures off, =kitty forces the protocol.
class ImageView : public Tui::ZWidget {
   public:
    explicit ImageView(Tui::ZWidget* parent = nullptr);
    ~ImageView() override;

    /// \a id identifies the picture for the terminal; \a note is shown while there is no picture.
    void setImage(const TerminalImage::Image* image, std::uint32_t id, const QString& note);

   protected:
    void paintEvent(Tui::ZPaintEvent* event) override;

   private:
    void place();

    const TerminalImage::Image* m_image = nullptr;
    std::uint32_t m_id = 0;
    QString m_note;
    bool m_kitty;
    bool m_connected = false;
    QRect m_placed;
    std::uint32_t m_placedId = 0;
    std::vector<std::uint32_t> m_sent;
};
