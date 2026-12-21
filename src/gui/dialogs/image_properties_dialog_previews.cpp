// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file image_properties_dialog_previews.cpp
/// @brief The pictures of Image Properties: the image with its look, and a sketch of how the
/// text wraps around it

#include "kalahari/gui/dialogs/image_properties_dialog.h"

#include "kalahari/editor/text_images.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/utils/tab_focus.h"
#include "kalahari/gui/widgets/color_menu.h"

#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPointF>
#include <QPolygonF>

#include <algorithm>
#include <array>
#include <cmath>

namespace kalahari::gui::dialogs {

namespace {

using editor::ImageBorderLine;
using editor::ImageCrop;
using editor::ImageProperties;
using editor::ImageWrap;

/// The points a picture of the text flowing around an image shows across its column
constexpr double WRAP_PICTURE_POINTS = 200.0;

/// The previews of the wrapping and the room: their frame lies on their edge pixels
constexpr double HALF_PIXEL = 0.5;

/// How the preview of the crop shades the parts cut off, in the color of the window
constexpr float CUT_OFF_SHADE_ALPHA = 0.75F;

/// The lines of the text of a preview: how faint they are, the share of the column the last line
/// of a paragraph takes, and what the sums of their heights may be off by
constexpr float TEXT_LINE_ALPHA = 0.4F;
constexpr double LAST_LINE_SHARE = 0.6;
constexpr double ROUNDING_ROOM = 0.01;

/// The image of a preview wrapped square: its share of the column's width, in lines high
constexpr double SQUARE_IMAGE_SHARE = 0.42;
constexpr int SQUARE_IMAGE_LINES = 4;

/// The mountain on the image of a preview: its corners in parts of the image, from its lower
/// left one
constexpr std::array<QPointF, 5> MOUNTAIN{QPointF(0.12, 0.85), QPointF(0.42, 0.35),
                                          QPointF(0.62, 0.6), QPointF(0.75, 0.45),
                                          QPointF(0.88, 0.85)};

}  // namespace

// =============================================================================
// ImagePreview
// =============================================================================

ImagePreview::ImagePreview(const QSize& size, QWidget* parent)
    : QFrame(parent)
    , m_size(size)
{
    setFrameShape(QFrame::StyledPanel);
    setFixedSize(size);
    setFocusPolicy(Qt::NoFocus);
}

void ImagePreview::setPicture(const QImage& picture, const QColor& automaticColor)
{
    m_picture = picture;
    m_automaticColor = automaticColor;
    update();
}

void ImagePreview::setImage(const ImageProperties& image, const QSizeF& shape)
{
    m_image = image;
    m_shape = shape;
    update();
}

void ImagePreview::setShowsCrop(bool shows)
{
    m_showsCrop = shows;
    update();
}

QSize ImagePreview::sizeHint() const
{
    return m_size;
}

void ImagePreview::paintEvent(QPaintEvent* event)
{
    QFrame::paintEvent(event);
    QPainter painter(this);
    const QRectF area = QRectF(contentsRect()).adjusted(6.0, 6.0, -6.0, -6.0);
    painter.fillRect(contentsRect(), palette().color(QPalette::Base));
    if (m_picture.isNull()) {
        //: The preview of an image whose file is missing. In Polish: Brak pliku obrazu
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(area, Qt::AlignCenter | Qt::TextWordWrap, tr("Image file missing"));
        return;
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    if (m_showsCrop) {
        // Turned and mirrored but whole, its cut off parts shaded
        ImageProperties whole = m_image;
        whole.crop = ImageCrop{};
        const QSize pixels = editor::shownPixels(m_picture.size(), whole);
        const QSizeF fitted = QSizeF(pixels).scaled(area.size(), Qt::KeepAspectRatio);
        const QRectF rect(area.center().x() - (fitted.width() / 2.0),
                          area.center().y() - (fitted.height() / 2.0), fitted.width(),
                          fitted.height());
        painter.drawImage(rect, editor::shownPicture(m_picture, whole, fitted.toSize().expandedTo(QSize(1, 1))));
        const ImageCrop crop = editor::shownCrop(m_image);
        const QRectF kept = rect.adjusted(rect.width() * crop.left / 100.0, rect.height() * crop.top / 100.0,
                                          -rect.width() * crop.right / 100.0,
                                          -rect.height() * crop.bottom / 100.0);
        QColor shade = palette().color(QPalette::Window);
        shade.setAlphaF(CUT_OFF_SHADE_ALPHA);
        QPainterPath cut;
        cut.addRect(rect);
        QPainterPath part;
        part.addRect(kept);
        painter.fillPath(cut.subtracted(part), shade);
        painter.setPen(QPen(palette().color(QPalette::Highlight), 1.0, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(kept.adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL));
        return;
    }

    // With its look and frame, in its shape (an own height stretches it), as large as fits
    const QSizeF picture =
        m_shape.isEmpty()
            ? QSizeF(editor::shownPixels(m_picture.size(), m_image)) * editor::IMAGE_POINTS_PER_PIXEL
            : m_shape;
    const double side = m_image.frameSide();
    const double shadow = m_image.shadow ? editor::IMAGE_SHADOW_POINTS : 0.0;
    const QSizeF box(picture.width() + (2.0 * side) + shadow,
                     picture.height() + (2.0 * side) + shadow);
    const double scale = std::min(area.width() / box.width(), area.height() / box.height());
    const QSizeF shownBox = box * scale;
    const QRectF outer(area.center().x() - (shownBox.width() / 2.0),
                       area.center().y() - (shownBox.height() / 2.0),
                       shownBox.width() - (shadow * scale), shownBox.height() - (shadow * scale));
    const QColor color = m_image.borderColor.isValid() ? m_image.borderColor : m_automaticColor;
    if (m_image.shadow) {
        QColor shade = color;
        shade.setAlphaF(editor::IMAGE_SHADOW_OPACITY);
        painter.fillRect(outer.translated(shadow * scale, shadow * scale), shade);
        painter.fillRect(outer, palette().color(QPalette::Base));
    }
    if (m_image.borderLine != ImageBorderLine::None) {
        const double width = std::max(1.0, m_image.borderWidth * scale);
        Qt::PenStyle style = Qt::SolidLine;
        if (m_image.borderLine == ImageBorderLine::Dashed) {
            style = Qt::DashLine;
        } else if (m_image.borderLine == ImageBorderLine::Dotted) {
            style = Qt::DotLine;
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, width, style, Qt::FlatCap, Qt::MiterJoin));
        const double half = width / 2.0;
        painter.drawRect(outer.adjusted(half, half, -half, -half));
        if (m_image.borderLine == ImageBorderLine::Double) {
            const double inner = width * (editor::DOUBLE_BORDER_LINES - 1.0);
            painter.drawRect(outer.adjusted(inner + half, inner + half, -inner - half, -inner - half));
        }
    }
    const QRectF rect = outer.adjusted(side * scale, side * scale, -side * scale, -side * scale);
    if (!rect.isEmpty()) {
        painter.drawImage(rect, editor::shownPicture(m_picture, m_image,
                                                     rect.size().toSize().expandedTo(QSize(1, 1))));
    }
}

// =============================================================================
// WrapPicture
// =============================================================================

WrapPicture::WrapPicture(const QSize& size, QWidget* parent)
    : QFrame(parent)
    , m_size(size)
{
    setFrameShape(QFrame::NoFrame);
    setMinimumSize(size);
}

void WrapPicture::setWrap(ImageWrap wrap, double above, double below, double beside)
{
    m_wrap = wrap;
    m_above = above;
    m_below = below;
    m_beside = beside;
    update();
}

QSize WrapPicture::sizeHint() const
{
    return m_size;
}

QPixmap WrapPicture::pixmap(ImageWrap wrap, const QSize& size, const QPalette& palette,
                            qreal devicePixelRatio)
{
    QPixmap pixmap(size * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    // The ways of the page Text Flow: the room of a new image, a page's end where it matters
    draw(painter, QRectF(QPointF(0, 0), QSizeF(size)), wrap, -1.0, -1.0, -1.0, palette);
    return pixmap;
}

void WrapPicture::paintEvent(QPaintEvent* event)
{
    QFrame::paintEvent(event);
    QPainter painter(this);
    const QSizeF room = QSizeF(m_size).scaled(QSizeF(size()), Qt::KeepAspectRatio);
    const QRectF rect(QPointF((width() - room.width()) / 2.0, (height() - room.height()) / 2.0),
                      room);
    draw(painter, rect, m_wrap, m_above, m_below, m_beside, palette());
}

namespace {

/// The margin of the sketch of a page of WrapPicture: a share of its width, at least a few
/// pixels
constexpr double SKETCH_MARGIN_SHARE = 0.08;
constexpr double SKETCH_LEAST_MARGIN = 4.0;

/// The lines of text the column of the sketch has room for, at least a few pixels apart
constexpr double SKETCH_LINES = 12.0;
constexpr double SKETCH_LEAST_PITCH = 4.0;

/// A line of text of the sketch: a share of the pitch, at least this thick
constexpr double SKETCH_LINE_SHARE = 0.45;
constexpr double SKETCH_LEAST_THICKNESS = 1.5;

/// An image in a paragraph of its own and at the end of a page: a share of the column
constexpr double SKETCH_IMAGE_SHARE = 0.6;

/// The end of a page in the sketch of the ways of an image: a share of the column from its top
constexpr double SKETCH_PAGE_END_SHARE = 0.45;

/// @brief The room around the image of the sketch, in pixels
struct SketchRoom {
    qreal above = 0.0;   ///< Above it
    qreal below = 0.0;   ///< Below it
    qreal beside = 0.0;  ///< Beside it, to the text
};

/// @brief Where the sketch of a page of WrapPicture is drawn, and how
struct WrapSketch {
    QPainter* painter = nullptr;  ///< The painter of the page
    QPalette palette;             ///< Its colors
    QRectF page;                  ///< The page
    QRectF column;                ///< The column of its text
    qreal pitch = 0.0;            ///< From a line of text to the next
    qreal thickness = 0.0;        ///< Of a line of text
};

/// @brief The sketch of @p page drawn with @p painter in the colors of @p palette
WrapSketch wrapSketchOf(QPainter& painter, const QRectF& page, const QPalette& palette)
{
    const qreal margin =
        std::max(SKETCH_LEAST_MARGIN, std::round(page.width() * SKETCH_MARGIN_SHARE));
    const QRectF column = page.adjusted(margin, margin, -margin, -margin);
    const qreal pitch = std::max(SKETCH_LEAST_PITCH, std::round(column.height() / SKETCH_LINES));
    return {.painter = &painter,
            .palette = palette,
            .page = page,
            .column = column,
            .pitch = pitch,
            .thickness = std::max(SKETCH_LEAST_THICKNESS, std::round(pitch * SKETCH_LINE_SHARE))};
}

/// @brief Lines of text of @p sketch from @p from down to @p to, from @p left to @p right, the
/// last one shorter when @p lastShort; where the next line would be
qreal sketchLines(const WrapSketch& sketch, qreal from, qreal to, qreal left, qreal right,
                  bool lastShort)
{
    QColor color = sketch.palette.color(QPalette::Text);
    color.setAlphaF(TEXT_LINE_ALPHA);
    qreal y = from;
    while (y + sketch.thickness <= to + ROUNDING_ROOM) {
        const bool last = lastShort && y + sketch.pitch + sketch.thickness > to + ROUNDING_ROOM;
        const qreal end = last ? left + ((right - left) * LAST_LINE_SHARE) : right;
        if (end - left >= 1.0) {
            sketch.painter->fillRect(QRectF(left, y, end - left, sketch.thickness), color);
        }
        y += sketch.pitch;
    }
    return y;
}

/// @brief The image of @p sketch in @p box: the color of a selection with a mountain on it
void sketchImage(const WrapSketch& sketch, const QRectF& box)
{
    sketch.painter->fillRect(box, sketch.palette.color(QPalette::Highlight));
    QPolygonF corners;
    for (const QPointF& corner : MOUNTAIN) {
        corners << box.topLeft() + QPointF(box.width() * corner.x(), box.height() * corner.y());
    }
    QPainterPath mountain;
    mountain.addPolygon(corners);
    mountain.closeSubpath();
    sketch.painter->fillPath(mountain, sketch.palette.color(QPalette::HighlightedText));
}

/// @brief An image on its side of the column (@p left: on the left), with the text beside it:
/// two lines across the column, the image with lines beside it, then lines across the column
/// again below it
void sketchSquare(const WrapSketch& sketch, bool left, const SketchRoom& room)
{
    const QRectF& column = sketch.column;
    qreal y = sketchLines(sketch, column.top(), column.top() + (2 * sketch.pitch) - 1.0,
                          column.left(), column.right(), true);
    const qreal width = column.width() * SQUARE_IMAGE_SHARE;
    const QRectF box(left ? column.left() : column.right() - width, y + room.above, width,
                     SQUARE_IMAGE_LINES * sketch.pitch);
    sketchImage(sketch, box);
    const qreal besideLeft = left ? box.right() + room.beside : column.left();
    const qreal besideRight = left ? column.right() : box.left() - room.beside;
    y = sketchLines(sketch, y, box.bottom() + room.below, besideLeft, besideRight, false);
    sketchLines(sketch, std::max(y, box.bottom() + room.below), column.bottom(), column.left(),
                column.right(), true);
}

/// @brief The end of a page, for the ways of an image: in the text the image goes on to the
/// next page with the text and leaves the rest empty; above and below the text (@p topBottom)
/// the text after it fills that rest
void sketchPageEnd(const WrapSketch& sketch, bool topBottom, const SketchRoom& room)
{
    const QRectF& column = sketch.column;
    const qreal edge = column.top() + (column.height() * SKETCH_PAGE_END_SHARE);
    const qreal filled = topBottom ? edge - 1.0 : column.top() + (2 * sketch.pitch) - 1.0;
    sketchLines(sketch, column.top(), filled, column.left(), column.right(), !topBottom);
    const QPen pen(sketch.palette.color(QPalette::Mid), 1.0, Qt::DashLine);
    sketch.painter->setPen(pen);
    sketch.painter->drawLine(QPointF(sketch.page.left(), edge), QPointF(sketch.page.right(), edge));
    const qreal width = column.width() * SKETCH_IMAGE_SHARE;
    const qreal margin = column.top() - sketch.page.top();
    const QRectF box(column.center().x() - (width / 2), edge + (margin / 2), width,
                     3 * sketch.pitch);
    sketchImage(sketch, box);
    sketchLines(sketch, box.bottom() + room.below, column.bottom(), column.left(), column.right(),
                true);
}

/// @brief An image in a paragraph of its own: lines, the room above, the image, the room
/// below, lines
void sketchParagraph(const WrapSketch& sketch, const SketchRoom& room)
{
    const QRectF& column = sketch.column;
    const qreal y = sketchLines(sketch, column.top(), column.top() + (3 * sketch.pitch) - 1.0,
                                column.left(), column.right(), true);
    const qreal width = column.width() * SKETCH_IMAGE_SHARE;
    const QRectF box(column.center().x() - (width / 2),
                     y - sketch.pitch + sketch.thickness + room.above, width, 4 * sketch.pitch);
    sketchImage(sketch, box);
    sketchLines(sketch, box.bottom() + room.below, column.bottom(), column.left(), column.right(),
                true);
}

}  // namespace

void WrapPicture::draw(QPainter& painter, const QRectF& rect, ImageWrap wrap, double above,
                       double below, double beside, const QPalette& palette)
{
    // A page of the paper's color, lines of text in the color of the text (pale), the image
    // in the color of a selection with a mountain on it. Negative room: the room of a new
    // image, and the end of a page where the way of the image shows there (in the text, the
    // empty rest of the page; above and below the text, the text filling it)
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const bool ways = above < 0.0;
    painter.fillRect(rect, palette.color(QPalette::Base));
    painter.setPen(QPen(palette.color(QPalette::Mid), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(rect.adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL));

    const WrapSketch sketch = wrapSketchOf(painter, rect, palette);
    const qreal scale = sketch.column.width() / WRAP_PICTURE_POINTS;
    const SketchRoom room = ways ? SketchRoom{.above = editor::DEFAULT_IMAGE_SPACE_ABOVE * scale,
                                              .below = editor::DEFAULT_IMAGE_SPACE_BELOW * scale,
                                              .beside = editor::DEFAULT_IMAGE_SPACE_BESIDE * scale}
                                 : SketchRoom{.above = above * scale,
                                              .below = below * scale,
                                              .beside = beside * scale};
    if (wrap == ImageWrap::SquareLeft || wrap == ImageWrap::SquareRight) {
        sketchSquare(sketch, wrap == ImageWrap::SquareLeft, room);
    } else if (ways) {
        sketchPageEnd(sketch, wrap == ImageWrap::TopBottom, room);
    } else {
        sketchParagraph(sketch, room);
    }
    painter.restore();
}

} // namespace kalahari::gui::dialogs
