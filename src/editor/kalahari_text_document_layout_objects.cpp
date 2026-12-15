// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_objects.cpp
/// @brief KalahariTextDocumentLayout: the objects of the text (lines, breaks, numbers) and
///        images

#include <kalahari/editor/kalahari_text_document_layout.h>

#include <kalahari/editor/detail/layout_internal.h>

#include <kalahari/editor/block_space.h>
#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QFileInfo>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QSvgRenderer>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>
#include <QTextOption>

#include <algorithm>
#include <cmath>
#include <optional>

namespace kalahari::editor {

using layout::layOutUnwrapped;
using layout::OBJECT_LINE_OPACITY;

namespace {

/// Size of the label of a page break, as a share of the document font
constexpr qreal PAGE_BREAK_LABEL_SCALE = 0.75;

/// Lines of the objects are this many times thinner than a line of Normal is high
constexpr qreal OBJECT_LINE_THINNESS = 20.0;

/// The points of a centimeter
constexpr qreal POINTS_PER_CENTIMETER = 72.0 / 2.54;

/// The width of the frame of a missing image of the file's own width, in centimeters
constexpr qreal MISSING_IMAGE_CENTIMETERS = 6.0;

/// The least height of the frame of a missing image, in lines of the document font, and
/// its height as a share of its width when that is more
constexpr qreal MISSING_IMAGE_LINES = 3.5;

constexpr qreal MISSING_IMAGE_RATIO = 0.25;

/// The size of the text of the frame of a missing image, as a share of the document font
constexpr qreal MISSING_IMAGE_LABEL_SCALE = 0.8;

/// The opacity of the background of the frame of a missing image, over the text's color
/// (QColor's alpha is a float)
constexpr float MISSING_IMAGE_FILL_OPACITY = 0.04F;

/// The picture of a broken image on the frame of a missing one, in lines of its label
constexpr qreal BROKEN_IMAGE_LINES = 1.6;

/// How far an image's shadow falls to the right and down (points)
constexpr qreal IMAGE_SHADOW_POINTS = 3.0;

/// How opaque an image's shadow is, in the color of its border
constexpr float IMAGE_SHADOW_OPACITY = 0.35F;

/// A double border line: two lines and the gap between them, each of the border's width
constexpr qreal DOUBLE_BORDER_LINES = 3.0;

/// The picture of a broken image on the frame of a missing one (24 units square), in the
/// color of the text
constexpr const char* BROKEN_IMAGE_SVG =
    "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\"><path fill=\"%1\" "
    "d=\"M21 5v6.59l-3-3.01-4 4.01-4-4-4 4-3-3.01V5c0-1.1.9-2 2-2h14c1.1 0 2 .9 2 2zm-3 "
    "6.42l3 3.01V19c0 1.1-.9 2-2 2H5c-1.1 0-2-.9-2-2v-6.58l3 2.99 4-4 4 4 4-3.99z\"/></svg>";

/// @brief A line of text laid out as the text of the document is, with its top left corner
///        at @p topLeft: its size does not depend on the painter's device (a printer's or a
///        PDF's resolves a font set on the painter at its own resolution)
void drawTextLine(QPainter* painter, const QString& text, const QFont& font,
                  const QPointF& topLeft) {
    QTextLayout layout(text, font);
    layOutUnwrapped(layout);
    layout.draw(painter, topLeft);
}

/// A line of text in the middle of @p area, laid out as the text of the document is
void drawCenteredLine(QPainter* painter, const QString& text, const QFont& font,
                      const QRectF& area) {
    QTextLayout layout(text, font);
    layOutUnwrapped(layout);
    if (layout.lineCount() == 0) {
        return;
    }
    const QTextLine line = layout.lineAt(0);
    layout.draw(painter, QPointF(area.left() + ((area.width() - line.naturalTextWidth()) / 2),
                                 area.top() + ((area.height() - line.height()) / 2)));
}

/// @p font at @p scale times its size, in its own unit (points, else pixels)
QFont scaledFont(QFont font, qreal scale) {
    if (font.pointSizeF() > 0) {
        font.setPointSizeF(font.pointSizeF() * scale);
    } else if (font.pixelSize() > 0) {
        font.setPixelSize(std::max(1, static_cast<int>(std::lround(font.pixelSize() * scale))));
    }
    return font;
}

/// @p rect less @p inset on each side
QRectF insetRect(const QRectF& rect, qreal inset) {
    return rect.adjusted(inset, inset, -inset, -inset);
}

/// The width of an image's border line, in points: a double one is two lines and the gap
/// between them
qreal borderLineWidth(const ImageProperties& image) {
    switch (image.borderLine) {
        case ImageBorderLine::None: return 0.0;
        case ImageBorderLine::Double: return image.borderWidth * DOUBLE_BORDER_LINES;
        case ImageBorderLine::Solid:
        case ImageBorderLine::Dashed:
        case ImageBorderLine::Dotted: break;
    }
    return image.borderWidth;
}

}  // anonymous namespace

void layout::layOutUnwrapped(QTextLayout& text) {
    QTextOption option;
    option.setWrapMode(QTextOption::NoWrap);
    option.setUseDesignMetrics(true);
    text.setTextOption(option);
    text.beginLayout();
    QTextLine line = text.createLine();
    if (line.isValid()) {
        line.setLineWidth(UNWRAPPED_LINE_WIDTH);
    }
    text.endLayout();
}

// =============================================================================
// Objects of the text
// =============================================================================

void KalahariTextDocumentLayout::resizeInlineObject(QTextInlineObject item, int posInDocument,
                                                    const QTextFormat& format) {
    if (const std::optional<ImageProperties> image = imageOf(format)) {
        // On the baseline, as a character: all of it above
        m_hasImages = true;
        const QSizeF size = imageSize(document()->findBlock(posInDocument), *image);
        item.setWidth(size.width());
        item.setAscent(size.height());
        item.setDescent(0.0);
        return;
    }
    if (isFootnoteFormat(format)) {
        // As wide as its number in a smaller font, as high as the text around it
        qreal ascent = 0.0;
        qreal descent = 0.0;
        item.setWidth(noteNumberWidth(posInDocument, format, &ascent, &descent));
        item.setAscent(ascent);
        item.setDescent(descent);
        return;
    }
    if (isFieldFormat(format)) {
        // As wide and as high as the text it shows, in the font of the text around it
        const QFont font = fieldFont(posInDocument, format);
        QTextLayout text(sizedFieldText(posInDocument, format), font);
        layOutUnwrapped(text);
        const QFontMetricsF metrics(font);
        item.setWidth(text.lineCount() > 0 ? text.lineAt(0).naturalTextWidth() : 0.0);
        item.setAscent(metrics.ascent());
        item.setDescent(metrics.descent());
        return;
    }
    const TextObject object = textObjectOf(format);
    if (object == TextObject::None) {
        return;
    }
    if (object == TextObject::FigureList) {
        // As wide as the line, as high as its rows; all of it above the baseline
        const qreal width = document()->textWidth();
        item.setWidth(width > 0 ? width : UNWRAPPED_LINE_WIDTH);
        item.setAscent(figureListPlacement().height);
        item.setDescent(0.0);
        return;
    }
    // As wide as the line (objects have no margins), as high as a line box of Normal; the
    // baseline where a line of the document font has it in such a box
    const qreal width = document()->textWidth();
    const qreal height = objectHeight(object);
    const QFontMetricsF metrics(document()->defaultFont());
    const qreal ascent =
        std::clamp(std::round((height + metrics.ascent() - metrics.descent()) / 2.0), 0.0, height);
    item.setWidth(width > 0 ? width : UNWRAPPED_LINE_WIDTH);
    item.setAscent(ascent);
    item.setDescent(height - ascent);
}

QSizeF KalahariTextDocumentLayout::intrinsicSize(QTextDocument* /*doc*/, int posInDocument,
                                                 const QTextFormat& format) {
    if (const std::optional<ImageProperties> image = imageOf(format)) {
        return imageSize(document()->findBlock(posInDocument), *image);
    }
    if (isFootnoteFormat(format)) {
        qreal ascent = 0.0;
        qreal descent = 0.0;
        const qreal width = noteNumberWidth(posInDocument, format, &ascent, &descent);
        return {width, ascent + descent};
    }
    if (isFieldFormat(format)) {
        const QFont font = fieldFont(posInDocument, format);
        QTextLayout text(sizedFieldText(posInDocument, format), font);
        layOutUnwrapped(text);
        return {text.lineCount() > 0 ? text.lineAt(0).naturalTextWidth() : 0.0,
                QFontMetricsF(font).height()};
    }
    const TextObject object = textObjectOf(format);
    if (object == TextObject::None) {
        return {};
    }
    const qreal width = document()->textWidth();
    return {width > 0 ? width : UNWRAPPED_LINE_WIDTH,
            object == TextObject::FigureList ? figureListPlacement().height
                                             : objectHeight(object)};
}

void KalahariTextDocumentLayout::drawObject(QPainter* painter, const QRectF& rect,
                                            QTextDocument* /*doc*/, int posInDocument,
                                            const QTextFormat& format) {
    drawInlineObject(painter, rect, QTextInlineObject(), posInDocument, format);
}

void KalahariTextDocumentLayout::drawInlineObject(QPainter* painter, const QRectF& rect,
                                                  QTextInlineObject item, int posInDocument,
                                                  const QTextFormat& format) {
    if (painter == nullptr) {
        return;
    }
    if (const std::optional<ImageProperties> image = imageOf(format)) {
        drawImage(painter, rect, *image);
        return;
    }
    const qreal ascent = item.isValid() ? item.ascent() : -1.0;  // -1: the font's
    if (isFootnoteFormat(format)) {
        drawNoteNumber(painter, rect, ascent, posInDocument, format);
        return;
    }
    if (isFieldFormat(format)) {
        drawField(painter, rect, ascent, posInDocument, format);
        return;
    }
    const TextObject object = textObjectOf(format);
    if (object == TextObject::FigureList) {
        drawFigureList(painter, rect, posInDocument);
    } else if (object != TextObject::None) {
        drawTextObject(painter, rect, object);
    }
}

void KalahariTextDocumentLayout::drawField(QPainter* painter, const QRectF& rect, qreal ascent,
                                           int position, const QTextFormat& format) const {
    // The text it shows on the baseline of its line, in the color of the text (the painter's
    // pen); its background is the view's (the render pipeline's). A page field shows the page
    // it is on now, in the room of the widest number of the pages
    const QFont font = fieldFont(position, format);
    QTextLayout text(fieldText(position, format).text, font);
    layOutUnwrapped(text);
    if (text.lineCount() == 0) {
        return;
    }
    const qreal baseline = rect.top() + (ascent >= 0.0 ? ascent : QFontMetricsF(font).ascent());
    text.draw(painter, QPointF(rect.left(), baseline - text.lineAt(0).ascent()));
}

void KalahariTextDocumentLayout::drawTextObject(QPainter* painter, const QRectF& rect,
                                                TextObject object) const {
    // In the color of the text (the painter's pen); lines as thin as the text's strokes
    const QColor textColor = painter->pen().color();
    const qreal thickness =
        std::max<qreal>(1.0, std::round(objectHeight(object) / OBJECT_LINE_THINNESS));
    const qreal middle = rect.top() + std::round(rect.height() / 2);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    switch (object) {
        case TextObject::HorizontalRule:
            painter->setPen(QPen(textColor, thickness, Qt::SolidLine, Qt::FlatCap));
            painter->drawLine(QPointF(rect.left(), middle), QPointF(rect.right(), middle));
            break;
        case TextObject::SceneBreak:
            if (const QString text = sceneBreakText(m_sceneBreakLook); !text.isEmpty()) {
                painter->setPen(textColor);
                drawCenteredLine(painter, text, document()->defaultFont(), rect);
            } else if (m_sceneBreakLook == SceneBreakLook::Line) {
                const qreal length = std::round(rect.width() * SCENE_BREAK_LINE_SHARE);
                const qreal left = rect.left() + std::round((rect.width() - length) / 2);
                painter->setPen(QPen(textColor, thickness, Qt::SolidLine, Qt::FlatCap));
                painter->drawLine(QPointF(left, middle), QPointF(left + length, middle));
            }
            break;
        case TextObject::PageBreak:
            // In every view, with the formatting marks or without them: the pages start the
            // next one, the line says why the text ends there (not on paper)
            if (!m_printed) {
                drawPageBreak(painter, rect, thickness, middle);
            }
            break;
        case TextObject::FigureList:  // drawFigureList()
        case TextObject::None:
            break;
    }
    painter->restore();
}

void KalahariTextDocumentLayout::drawPageBreak(QPainter* painter, const QRectF& rect,
                                               qreal thickness, qreal middle) const {
    // A dashed line in a shade of the text's color (the painter's pen), with its label in a
    // gap in the middle
    QColor markColor = painter->pen().color();
    markColor.setAlphaF(markColor.alphaF() * OBJECT_LINE_OPACITY);
    const QFont labelFont = scaledFont(document()->defaultFont(), PAGE_BREAK_LABEL_SCALE);
    const QString label = tr("Page Break");
    const QFontMetricsF labelMetrics(labelFont);
    const qreal gap = std::round(labelMetrics.horizontalAdvance(label) +
                                 (2 * labelMetrics.averageCharWidth()));
    const qreal gapLeft = rect.left() + std::round((rect.width() - gap) / 2);
    painter->setPen(QPen(markColor, thickness, Qt::DashLine, Qt::FlatCap));
    if (gapLeft > rect.left()) {
        painter->drawLine(QPointF(rect.left(), middle), QPointF(gapLeft, middle));
        painter->drawLine(QPointF(gapLeft + gap, middle), QPointF(rect.right(), middle));
    }
    painter->setPen(markColor);
    drawCenteredLine(painter, label, labelFont, rect);
}

// =============================================================================
// Images
// =============================================================================

qreal KalahariTextDocumentLayout::imageLineWidth(const QTextBlock& block) const {
    const BlockMetrics& metrics = blockMetrics(block);
    return std::max<qreal>(1.0, areaWidth(block) - metrics.leftMargin - metrics.rightMargin);
}

qreal KalahariTextDocumentLayout::widestImage(const QTextBlock& block) const {
    // Never wider than the line, the first one of the paragraph too (its indent, or the
    // number of a list item, as layoutBlock() places them)
    const BlockMetrics& metrics = blockMetrics(block);
    const qreal lineWidth = imageLineWidth(block);
    const Qt::Alignment own = ownAlignment(block.blockFormat());
    const Qt::Alignment alignment = own.toInt() != 0 ? own : metrics.alignment;
    const bool leadingAligned = !(alignment & (Qt::AlignRight | Qt::AlignHCenter));
    qreal ownIndent = metrics.firstLineIndent;
    if (metrics.listItem) {
        ownIndent = markerOverflow(block, metrics);
    } else if (tableOf(block) != nullptr) {
        ownIndent = 0.0;
    }
    const qreal firstIndent =
        leadingAligned ? std::clamp(ownIndent, -metrics.leftMargin, lineWidth / 2.0) : 0.0;
    return std::max<qreal>(1.0, lineWidth - std::max<qreal>(0.0, firstIndent));
}

QMarginsF KalahariTextDocumentLayout::imageFrameMargins(const ImageProperties& image) const {
    if (!image.hasFrame()) {
        return {};
    }
    const qreal pixels = packagePixels();
    const qreal side = std::round((borderLineWidth(image) + image.borderPadding) * pixels);
    const qreal shadow = image.shadow ? std::round(IMAGE_SHADOW_POINTS * pixels) : 0.0;
    return {side, side, side + shadow, side + shadow};
}

ImageProperties KalahariTextDocumentLayout::imageOfWidth(const QTextBlock& block,
                                                         const ImageProperties& image,
                                                         qreal width) const {
    // The width of the image's box: its picture is narrower by the frame
    const QMarginsF frame = imageFrameMargins(image);
    const qreal picture = std::max<qreal>(1.0, width - frame.left() - frame.right());
    ImageProperties resized = image;
    if (image.unit == ImageWidthUnit::Centimeters) {
        resized.width =
            std::round(picture / (POINTS_PER_CENTIMETER * packagePixels()) * 100.0) / 100.0;
    } else {
        resized.unit = ImageWidthUnit::Percent;
        resized.width = std::max(MIN_IMAGE_PERCENT,
                                 std::round(picture / imageLineWidth(block) * 100.0));
    }
    // An own height changes with the width: the image keeps its shape
    if (image.height > 0.0) {
        const QSizeF shown = imageSize(block, image);
        const qreal before = shown.width() - frame.left() - frame.right();
        if (before >= 1.0) {
            resized.height = std::round(image.height * picture / before * 100.0) / 100.0;
        }
    }
    return normalizedImage(resized);
}

QSizeF KalahariTextDocumentLayout::imageSize(const QTextBlock& block,
                                             const ImageProperties& image) const {
    const BlockMetrics& metrics = blockMetrics(block);
    const qreal lineWidth = imageLineWidth(block);
    const qreal widest = widestImage(block);

    // The file's pixels at 96 an inch (cropped and turned), centimeters shown as the style's
    // points are
    const qreal pixels = packagePixels();
    const ImageStore* const store = m_imageStore.get();
    const std::optional<QSize> natural =
        store != nullptr ? store->shownPixelSize(image) : std::nullopt;
    const QMarginsF frame = imageFrameMargins(image);
    const qreal frameWidth = frame.left() + frame.right();
    const qreal frameHeight = frame.top() + frame.bottom();
    qreal width = 0.0;
    switch (image.unit) {
        case ImageWidthUnit::Natural:
            width = natural ? natural->width() * POINTS_PER_INCH / IMAGE_PIXELS_PER_INCH * pixels
                            : MISSING_IMAGE_CENTIMETERS * POINTS_PER_CENTIMETER * pixels;
            break;
        case ImageWidthUnit::Percent:
            width = lineWidth * image.width / 100.0;
            break;
        case ImageWidthUnit::Centimeters:
            width = image.width * POINTS_PER_CENTIMETER * pixels;
            break;
    }
    width = std::max<qreal>(1.0, width);
    qreal height = 0.0;
    if (image.height > 0.0) {
        height = image.height * POINTS_PER_CENTIMETER * pixels;
    } else if (natural) {
        height = width * natural->height() / natural->width();
    } else {
        const qreal line = QFontMetricsF(document()->defaultFont()).height();
        height = std::max(line * MISSING_IMAGE_LINES, width * MISSING_IMAGE_RATIO);
    }
    // The box with its frame never wider than the line: the picture smaller, in its shape
    const qreal widestPicture = std::max<qreal>(1.0, widest - frameWidth);
    if (width > widestPicture) {
        height *= widestPicture / width;
        width = widestPicture;
    }

    // Never higher than a page's text, with the rest of its line's box and the paragraph's
    // spacing: an image higher than a page could never be placed on one
    if (m_pageFlow.textHeight > 0) {
        const qreal rest =
            std::max<qreal>(0.0, boxHeightOf(metrics.emptyLineHeight, metrics) - metrics.emptyAscent);
        const qreal tallest = m_pageFlow.textHeight - rest - metrics.spaceBefore -
                              metrics.spaceAfter - frameHeight;
        if (tallest >= 1.0 && height > tallest) {
            width *= tallest / height;
            height = tallest;
        }
    }
    return {std::max(1.0, std::round(width)) + frameWidth,
            std::max(1.0, std::round(height)) + frameHeight};
}

bool KalahariTextDocumentLayout::isImageMissing(const ImageProperties& image) const {
    const ImageStore* const store = m_imageStore.get();
    return store == nullptr || !store->pixelSize(image.source);
}

std::optional<QRectF> KalahariTextDocumentLayout::imageRect(int position) const {
    const std::optional<ImageProperties> image = editor::imageAt(*document(), position);
    if (!image) {
        return std::nullopt;
    }
    const QTextBlock block = document()->findBlock(position);
    const QTextLayout* layout = block.layout();
    if (layout == nullptr || layout->lineCount() == 0) {
        return std::nullopt;
    }
    const int offset = position - block.position();
    const QTextLine line = layout->lineForTextPosition(offset);
    if (!line.isValid()) {
        return std::nullopt;
    }
    // Qt draws an object from its line's baseline up (QTextLine::draw())
    const qreal left = line.cursorToX(offset);
    const qreal right = line.cursorToX(offset + 1);
    const qreal height = imageSize(block, *image).height();
    const qreal baseline = line.y() + line.ascent();
    return QRectF(std::min(left, right), baseline - height, std::abs(right - left), height);
}

void KalahariTextDocumentLayout::drawImageFrame(QPainter* painter, const QRectF& box,
                                                const ImageProperties& image) const {
    const qreal pixels = packagePixels();
    const qreal shadow = image.shadow ? std::round(IMAGE_SHADOW_POINTS * pixels) : 0.0;
    // The frame's outer edge: the box less the room of the shadow
    const QRectF outer = box.adjusted(0.0, 0.0, -shadow, -shadow);
    const QColor color = image.borderColor.isValid() ? image.borderColor : painter->pen().color();
    painter->save();
    if (image.shadow) {
        QColor shade = color;
        shade.setAlphaF(shade.alphaF() * IMAGE_SHADOW_OPACITY);
        painter->fillRect(outer.translated(shadow, shadow), shade);
        // The paper under the picture, so the shadow shows only beside it (a transparent
        // picture, its padding)
        painter->fillRect(outer, painter->background());
    }
    if (image.borderLine != ImageBorderLine::None) {
        const qreal width = std::max<qreal>(1.0, image.borderWidth * pixels);
        Qt::PenStyle style = Qt::SolidLine;
        if (image.borderLine == ImageBorderLine::Dashed) {
            style = Qt::DashLine;
        } else if (image.borderLine == ImageBorderLine::Dotted) {
            style = Qt::DotLine;
        }
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(color, width, style, Qt::FlatCap, Qt::MiterJoin));
        painter->drawRect(insetRect(outer, width / 2));
        if (image.borderLine == ImageBorderLine::Double) {
            const qreal inner = width * (DOUBLE_BORDER_LINES - 1.0);
            painter->drawRect(insetRect(outer, inner + (width / 2)));
        }
    }
    painter->restore();
}

void KalahariTextDocumentLayout::drawImage(QPainter* painter, const QRectF& box,
                                           const ImageProperties& image) const {
    // On paper a missing image is left out (the export reports it)
    if (box.isEmpty() || (m_printed && isImageMissing(image))) {
        return;
    }
    // The picture inside its frame: the border, the room around the picture, the shadow
    const QRectF rect = box.marginsRemoved(imageFrameMargins(image));
    if (image.hasFrame()) {
        drawImageFrame(painter, box, image);
    }
    if (rect.isEmpty()) {
        return;
    }
    if (const ImageStore* const store = m_imageStore.get(); store != nullptr) {
        // The picture in the pixels it takes on the screen: sharp at every zoom
        const QRectF device = painter->deviceTransform().mapRect(rect);
        const QSize pixels(std::max(1, qRound(device.width())), std::max(1, qRound(device.height())));
        const QImage picture = store->shownImage(image, pixels);
        if (!picture.isNull()) {
            painter->save();
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawImage(rect, picture);
            painter->restore();
            return;
        }
    }
    drawMissingImage(painter, rect, image);
}

void KalahariTextDocumentLayout::drawMissingImage(QPainter* painter, const QRectF& rect,
                                                  const ImageProperties& image) const {
    // A dashed frame with the picture of a broken image, in the frame's color (of the
    // settings; else a shade of the text's), the file's name and what is wrong, in the color
    // of the text
    const QColor textColor = painter->pen().color();
    QColor lineColor = textColor;
    lineColor.setAlphaF(lineColor.alphaF() * OBJECT_LINE_OPACITY);
    if (m_missingImageColor.isValid()) {
        lineColor = m_missingImageColor;
    }
    QColor fillColor = lineColor;
    fillColor.setAlphaF(MISSING_IMAGE_FILL_OPACITY);
    const qreal thickness = std::max<qreal>(1.0, std::round(objectHeight(TextObject::HorizontalRule) /
                                                            OBJECT_LINE_THINNESS));
    painter->save();
    painter->setClipRect(rect, Qt::IntersectClip);
    painter->setRenderHint(QPainter::Antialiasing, false);
    const QRectF frame = insetRect(rect, thickness / 2);
    painter->fillRect(frame, fillColor);
    painter->setPen(QPen(lineColor, thickness, Qt::DashLine, Qt::FlatCap));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(frame);

    const QFont labelFont = scaledFont(document()->defaultFont(), MISSING_IMAGE_LABEL_SCALE);
    QFont nameFont = labelFont;
    nameFont.setWeight(QFont::DemiBold);
    const QFontMetricsF labelMetrics(labelFont);
    const QFontMetricsF nameMetrics(nameFont);
    const qreal gap = std::round(labelMetrics.averageCharWidth());
    const qreal glyph = std::round(labelMetrics.height() * BROKEN_IMAGE_LINES);
    const qreal textWidth = std::max<qreal>(0.0, rect.width() - glyph - (4 * gap));
    const QString name = nameMetrics.elidedText(QFileInfo(image.source).fileName(),
                                                Qt::ElideMiddle, textWidth);
    //: The frame of an image whose file is not there, under the file's name. In Polish: Brak
    //: pliku obrazu
    const QString label = labelMetrics.elidedText(tr("Image file missing"), Qt::ElideRight, textWidth);
    const qreal labelWidth =
        std::max(nameMetrics.horizontalAdvance(name), labelMetrics.horizontalAdvance(label));
    const qreal contentWidth = glyph + gap + labelWidth;
    const qreal left = rect.left() + std::max(gap, std::round((rect.width() - contentWidth) / 2));
    const qreal middle = rect.top() + (rect.height() / 2);

    QSvgRenderer broken(QString::fromLatin1(BROKEN_IMAGE_SVG).arg(lineColor.name()).toUtf8());
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->save();
    painter->setOpacity(painter->opacity() * lineColor.alphaF());
    broken.render(painter, QRectF(left, std::round(middle - (glyph / 2)), glyph, glyph));
    painter->restore();
    painter->setPen(textColor);
    const qreal textLeft = left + glyph + gap;
    const qreal textTop = middle - ((nameMetrics.height() + labelMetrics.height()) / 2);
    drawTextLine(painter, name, nameFont, QPointF(textLeft, textTop));
    drawTextLine(painter, label, labelFont, QPointF(textLeft, textTop + nameMetrics.height()));
    painter->restore();
}

}  // namespace kalahari::editor
