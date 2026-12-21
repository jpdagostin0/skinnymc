// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <QByteArray>
#include <QRect>

#include <Tui/ZPainter.h>
#include <Tui/ZWidget.h>

namespace TerminalImage {

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

/// A decoded picture with the id the terminal knows it by.
struct Picture {
    std::uint32_t id;
    Image image;
};

/// Decode a PNG, JPEG, GIF or WebP and shrink it to at most \a maxSize pixels on its longer side.
std::optional<Image> decode(const QByteArray& data, int maxSize);

/// Width / height of one terminal cell in pixels (2.0 if the terminal doesn't say).
double cellAspect();

/// Whether pictures are shown at all (SKINNYMC_IMAGES=0 turns them off).
bool enabled();

/// Whether pictures go through the kitty graphics protocol (kitty, Ghostty, WezTerm; SKINNYMC_IMAGES=kitty forces it).
/// Otherwise they are drawn with "▀" cells, two pixels per cell.
bool kitty();

/// Draws \a image into \a cells with "▀" cells.
void paintBlocks(Tui::ZPainter* painter, const Image& image, QRect cells);

}  // namespace TerminalImage

/// The kitty-protocol pictures of one widget. Fill it while painting (clear, then add); after each frame it
/// updates the terminal, and it hides the pictures while another window has the focus (they'd cover it).
class KittyLayer : public QObject {
   public:
    explicit KittyLayer(Tui::ZWidget* owner);
    ~KittyLayer() override;

    void clear();
    void add(const TerminalImage::Picture* picture, QRect cells);

   private:
    struct Placement {
        const TerminalImage::Picture* picture;
        QRect rect;  // terminal cells
        std::uint32_t placementId;
        bool operator==(const Placement& other) const { return picture == other.picture && rect == other.rect; }
    };
    void sync();

    Tui::ZWidget* m_owner;
    bool m_connected = false;
    std::vector<Placement> m_wanted;
    std::vector<Placement> m_placed;
};

/// Shows one picture, or a note while there is none.
class ImageView : public Tui::ZWidget {
   public:
    explicit ImageView(Tui::ZWidget* parent = nullptr);

    void setPicture(const TerminalImage::Picture* picture, const QString& note);

   protected:
    void paintEvent(Tui::ZPaintEvent* event) override;

   private:
    const TerminalImage::Picture* m_picture = nullptr;
    QString m_note;
    KittyLayer* m_layer;
};
