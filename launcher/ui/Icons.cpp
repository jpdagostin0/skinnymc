// SPDX-License-Identifier: GPL-3.0-only
#include "Icons.h"

#include <QAction>
#include <QFile>
#include <QGuiApplication>
#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QSvgRenderer>
#include <QWidget>

// Q_INIT_RESOURCE has to be used outside of any namespace
static void initIconResources()
{
    Q_INIT_RESOURCE(icons);
}

namespace {

QSvgRenderer& atlas()
{
    static QSvgRenderer s_renderer = [] {
        initIconResources();
        return QSvgRenderer(QStringLiteral(":/icons/atlas.svg"));
    }();
    return s_renderer;
}

/// Renders one atlas cell, recoloured with the palette's text colour for the requested mode.
class AtlasIconEngine final : public QIconEngine {
   public:
    explicit AtlasIconEngine(QString id) : m_id(std::move(id)) {}

    QString key() const override { return QStringLiteral("atlas"); }
    QIconEngine* clone() const override { return new AtlasIconEngine(m_id); }
    QString iconName() override { return m_id; }
    bool isNull() override { return false; }

    QSize actualSize(const QSize& size, QIcon::Mode /*mode*/, QIcon::State /*state*/) override
    {
        const int side = qMin(size.width(), size.height());
        return { side, side };
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal scale = painter->device() != nullptr ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
        const QPixmap pixmap = scaledPixmap(rect.size(), mode, state, scale);
        const QSize logical = actualSize(rect.size(), mode, state);
        QRect target(QPoint(0, 0), logical);
        target.moveCenter(rect.center());
        painter->drawPixmap(target, pixmap);
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return scaledPixmap(size, mode, state, 1.0); }

    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        const QSize pixels = (QSizeF(actualSize(size, mode, state)) * scale).toSize();
        if (pixels.isEmpty()) {
            return {};
        }
        const QColor color = tint(mode);
        const QString cacheKey =
            QStringLiteral("atlas/%1/%2x%3/%4").arg(m_id).arg(pixels.width()).arg(pixels.height()).arg(color.rgba(), 8, 16);

        QPixmap result;
        if (!QPixmapCache::find(cacheKey, &result)) {
            QImage image(pixels, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            {
                QPainter painter(&image);
                atlas().render(&painter, m_id, QRectF(QPointF(0, 0), pixels));
                painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
                painter.fillRect(image.rect(), color);
            }
            result = QPixmap::fromImage(std::move(image));
            QPixmapCache::insert(cacheKey, result);
        }
        result.setDevicePixelRatio(scale);
        return result;
    }

   private:
    static QColor tint(QIcon::Mode mode)
    {
        const QPalette palette = QGuiApplication::palette();
        switch (mode) {
            case QIcon::Disabled:
                return palette.color(QPalette::Disabled, QPalette::WindowText);
            case QIcon::Selected:
                return palette.color(QPalette::HighlightedText);
            default:
                return palette.color(QPalette::WindowText);
        }
    }

    QString m_id;
};

}  // namespace

namespace Icons {

QIcon get(const QString& name)
{
    if (name.isEmpty()) {
        return {};
    }
    if (atlas().elementExists(name)) {
        return QIcon(new AtlasIconEngine(name));
    }
    for (const auto* suffix : { ".svg", ".png" }) {
        const QString path = QStringLiteral(":/icons/") + name + QLatin1String(suffix);
        if (QFile::exists(path)) {
            return QIcon(path);
        }
    }
    return QIcon::fromTheme(name);
}

void applyTo(QWidget* root)
{
    for (auto* action : root->findChildren<QAction*>()) {
        const QString name = action->property("iconName").toString();
        if (!name.isEmpty()) {
            action->setIcon(get(name));
        }
    }
}

}  // namespace Icons
