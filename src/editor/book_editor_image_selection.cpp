// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_image_selection.cpp
/// @brief BookEditor: the selected image – its handles, resizing, drawing and context menu

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>

#include <QFileInfo>
#include <QFontMetricsF>
#include <QLocale>
#include <QMenu>
#include <QMetaMethod>
#include <QPainter>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QTextBlock>

#include <algorithm>
#include <cmath>
#include <optional>

namespace kalahari::editor {

namespace {

/// The side of a handle in a corner of the selected image, in the widget's pixels
constexpr qreal IMAGE_HANDLE_SIZE = 7.0;

/// How far from a handle a press still takes it, in the widget's pixels
constexpr qreal IMAGE_HANDLE_REACH = 3.0;

/// The narrowest an image is resized to, in the widget's pixels
constexpr qreal MIN_RESIZED_IMAGE = 8.0;

/// The space between the label of a resized image and its corner, and inside the label
constexpr qreal IMAGE_LABEL_GAP = 6.0;
constexpr qreal IMAGE_LABEL_PADDING = 4.0;

/// The dashes of the outline of a resize's preview
constexpr qreal IMAGE_PREVIEW_DASH = 3.0;

/// Half a pixel: a line of one pixel drawn along the edge of a rectangle, not across it
constexpr qreal HALF_PIXEL = 0.5;

/// Whether a corner is on the right of its image, and at its bottom
bool isRightCorner(int corner) { return corner == 1 || corner == 3; }
bool isBottomCorner(int corner) { return corner >= 2; }

/// A color without its transparency: the lines drawn in the selection's color
QColor opaque(const QColor& color) { return {color.rgb()}; }

/// Add actions to a menu, a separator for each null one
void appendActions(QMenu& menu, const QList<QAction*>& actions)
{
    for (QAction* action : actions) {
        if (action != nullptr) {
            menu.addAction(action);
        } else {
            menu.addSeparator();
        }
    }
}

/// Add a submenu of actions to a menu, unless there are none
void appendSubmenu(QMenu& menu, const QString& title, const QList<QAction*>& actions)
{
    if (actions.isEmpty()) {
        return;
    }
    QMenu* submenu = menu.addMenu(title);
    submenu->setToolTipsVisible(true);
    appendActions(*submenu, actions);
}

}  // namespace

// =============================================================================
// The handles and resizing
// =============================================================================

QRectF BookEditor::imageHandleRect(const QRectF& image, ImageCorner corner)
{
    const int index = static_cast<int>(corner);
    const QPointF center(isRightCorner(index) ? image.right() : image.left(),
                         isBottomCorner(index) ? image.bottom() : image.top());
    const qreal half = IMAGE_HANDLE_SIZE / 2;
    return {center - QPointF(half, half), QSizeF(IMAGE_HANDLE_SIZE, IMAGE_HANDLE_SIZE)};
}

std::optional<BookEditor::ImageCorner> BookEditor::imageHandleAt(const QPointF& widgetPos) const
{
    const std::optional<int> position = selectedImage();
    if (!position || m_readOnly || imageCropping() != nullptr) {
        return std::nullopt;
    }
    const std::optional<QRectF> rect = imageRect(*position);
    if (!rect) {
        return std::nullopt;
    }
    for (const ImageCorner corner : {ImageCorner::TopLeft, ImageCorner::TopRight,
                                     ImageCorner::BottomLeft, ImageCorner::BottomRight}) {
        const QRectF handle = imageHandleRect(*rect, corner).adjusted(
            -IMAGE_HANDLE_REACH, -IMAGE_HANDLE_REACH, IMAGE_HANDLE_REACH, IMAGE_HANDLE_REACH);
        if (handle.contains(widgetPos)) {
            return corner;
        }
    }
    return std::nullopt;
}

bool BookEditor::pressImage(const QPointF& widgetPos)
{
    const std::optional<ImageCorner> corner = imageHandleAt(widgetPos);
    if (const std::optional<int> selected = selectedImage(); corner && selected) {
        const std::optional<QRectF> rect = imageRect(*selected);
        if (rect && !rect->isEmpty()) {
            m_imageResize = ImageResize{.position = *selected,
                                        .corner = *corner,
                                        .start = *rect,
                                        .pressed = widgetPos,
                                        .preview = *rect};
            update();
            return true;
        }
    }
    const std::optional<int> position = imagePositionAt(widgetPos);
    if (!position) {
        return false;
    }
    // Selected; a drag moves it as selected text, let go it stays selected
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);
    selectImage(*position);
    m_imagePressed = true;
    m_textDragPending = true;
    m_textDragStartPos = widgetPos;
    return true;
}

void BookEditor::dragImageHandle(const QPointF& widgetPos)
{
    if (!m_imageResize || !m_textBuffer || !m_renderPipeline) {
        return;
    }
    ImageResize& resize = *m_imageResize;
    const auto* layout =
        qobject_cast<KalahariTextDocumentLayout*>(m_textBuffer->documentLayout());
    const QTextBlock block = m_textBuffer->findBlock(resize.position);
    if (layout == nullptr || !block.isValid()) {
        return;
    }
    const int corner = static_cast<int>(resize.corner);
    const QRectF& start = resize.start;
    const qreal ratio = start.height() / start.width();

    // In proportion: the width of the handle's move across, or of its move down, whichever
    // makes the image larger; never wider than its line
    const qreal across =
        (widgetPos.x() - resize.pressed.x()) * (isRightCorner(corner) ? 1.0 : -1.0);
    const qreal down =
        (widgetPos.y() - resize.pressed.y()) * (isBottomCorner(corner) ? 1.0 : -1.0);
    const qreal widest =
        layout->widestImage(block) * m_renderPipeline->context().computed.viewScale;
    const qreal width =
        std::clamp(std::max(start.width() + across, (start.height() + down) / ratio),
                   std::min(MIN_RESIZED_IMAGE, widest), std::max(widest, 1.0));
    const qreal height = width * ratio;

    // From the corner across from the handle
    const qreal left = isRightCorner(corner) ? start.left() : start.right() - width;
    const qreal top = isBottomCorner(corner) ? start.top() : start.bottom() - height;
    resize.preview = QRectF(left, top, width, height);
    update();
}

void BookEditor::finishImageResize()
{
    if (!m_imageResize) {
        return;
    }
    const ImageResize resize = *m_imageResize;
    m_imageResize.reset();
    const qreal scale = m_renderPipeline ? m_renderPipeline->context().computed.viewScale : 1.0;
    if (resize.preview.size() != resize.start.size() && scale > 0.0) {
        setImageLayoutWidth(resize.position, resize.preview.width() / scale);
    }
    update();
}

QString BookEditor::imageWidthLabel(int position, qreal widgetWidth) const
{
    const std::optional<ImageProperties> image =
        m_textBuffer ? editor::imageAt(*m_textBuffer, position) : std::nullopt;
    const auto* layout =
        m_textBuffer ? qobject_cast<KalahariTextDocumentLayout*>(m_textBuffer->documentLayout())
                     : nullptr;
    const qreal scale = m_renderPipeline ? m_renderPipeline->context().computed.viewScale : 0.0;
    if (!image || layout == nullptr || !(scale > 0.0)) {
        return {};
    }
    const ImageProperties resized =
        layout->imageOfWidth(m_textBuffer->findBlock(position), *image, widgetWidth / scale);
    if (resized.unit == ImageWidthUnit::Centimeters) {
        //: The width of an image being resized by a handle. In Polish: %1 cm
        return tr("%1 cm").arg(QLocale().toString(resized.width, 'f', 2));
    }
    //: The width of an image being resized by a handle, a whole percent of the lines of its
    //: paragraph. In Polish: %1% szerokości tekstu
    return tr("%1% of the text width").arg(QLocale().toString(qRound(resized.width)));
}

// =============================================================================
// Drawing
// =============================================================================

void BookEditor::paintImageSelection(QPainter& painter) const
{
    if (!m_textBuffer || !m_renderPipeline || !hasSelection()) {
        return;
    }
    const std::optional<int> selected = selectedImage();
    if (!selected) {
        paintSelectedTextImages(painter);
    } else if (const ImageCropping* cropping = imageCropping();
               cropping != nullptr && cropping->position == *selected) {
        // Being cropped: its marks instead of the frame
        paintImageCropping(painter);
    } else {
        paintSelectedImage(painter, *selected);
    }
}

void BookEditor::paintSelectedTextImages(QPainter& painter) const
{
    // Among selected text the images take the selection's color, as the letters' background;
    // only those of the paragraphs in view
    const SelectionRange sel = m_selection.normalized();
    const auto& computed = m_renderPipeline->context().computed;
    const QTextBlock first =
        m_textBuffer->findBlockByNumber(static_cast<int>(computed.firstVisibleParagraph));
    const QTextBlock last =
        m_textBuffer->findBlockByNumber(static_cast<int>(computed.lastVisibleParagraph));
    const int from =
        std::max(calculateAbsolutePosition(sel.start), first.isValid() ? first.position() : 0);
    const int to = std::min(calculateAbsolutePosition(sel.end),
                            last.isValid() ? last.position() + last.length()
                                           : m_textBuffer->characterCount());
    for (const int position : imagePositions(*m_textBuffer, from, to)) {
        if (const std::optional<QRectF> rect = imageRect(position)) {
            painter.fillRect(*rect, m_appearance.colors.selection);
        }
    }
}

void BookEditor::paintSelectedImage(QPainter& painter, int position) const
{
    const std::optional<QRectF> rect = imageRect(position);
    if (!rect) {
        return;
    }
    painter.save();
    paintImageFrame(painter, *rect);
    if (m_imageResize && m_imageResize->position == position) {
        paintImageResize(painter, *m_imageResize);
    } else if (!m_imageResize && m_keyResizedImage == position) {
        // Resized by Ctrl+] or Ctrl+[: its new width beside its bottom right corner for a
        // moment
        paintImageLabel(painter, imageWidthLabel(position, rect->width()),
                        rect->bottomRight() + QPointF(IMAGE_LABEL_GAP, IMAGE_LABEL_GAP));
    }
    painter.restore();
}

void BookEditor::paintImageFrame(QPainter& painter, const QRectF& image) const
{
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(opaque(m_appearance.colors.selection), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(image.translated(-HALF_PIXEL, -HALF_PIXEL));
    if (m_readOnly) {
        return;
    }
    painter.setBrush(m_appearance.colors.background(m_appearance.colorMode));
    for (const ImageCorner corner : {ImageCorner::TopLeft, ImageCorner::TopRight,
                                     ImageCorner::BottomLeft, ImageCorner::BottomRight}) {
        painter.drawRect(imageHandleRect(image, corner).adjusted(0.0, 0.0, -1.0, -1.0));
    }
}

void BookEditor::paintImageResize(QPainter& painter, const ImageResize& resize) const
{
    const QRectF& preview = resize.preview;
    QPen dashed(opaque(m_appearance.colors.selection), 1.0, Qt::CustomDashLine);
    dashed.setDashPattern({IMAGE_PREVIEW_DASH, IMAGE_PREVIEW_DASH});
    painter.setPen(dashed);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(preview.translated(-HALF_PIXEL, -HALF_PIXEL));

    // The label beside the handle, off the preview
    const QString label = imageWidthLabel(resize.position, preview.width());
    const QSizeF size = imageLabelSize(label);
    const int corner = static_cast<int>(resize.corner);
    const qreal x = isRightCorner(corner) ? preview.right() + IMAGE_LABEL_GAP
                                          : preview.left() - IMAGE_LABEL_GAP - size.width();
    const qreal y = isBottomCorner(corner) ? preview.bottom() + IMAGE_LABEL_GAP
                                           : preview.top() - IMAGE_LABEL_GAP - size.height();
    paintImageLabel(painter, label, QPointF(x, y));
}

QSizeF BookEditor::imageLabelSize(const QString& label) const
{
    const QFontMetricsF metrics(font());
    return {metrics.horizontalAdvance(label) + (2 * IMAGE_LABEL_PADDING),
            metrics.height() + IMAGE_LABEL_PADDING};
}

void BookEditor::paintImageLabel(QPainter& painter, const QString& label, const QPointF& at) const
{
    if (label.isEmpty()) {
        return;
    }
    const QSizeF size = imageLabelSize(label);
    // Inside the view, off its scroll bars, where the image is near its edge
    const bool rightBar = m_verticalScrollBar != nullptr && !m_verticalScrollBar->isHidden();
    const bool bottomBar = m_horizontalScrollBar != nullptr && !m_horizontalScrollBar->isHidden();
    const qreal right = width() - (rightBar ? m_verticalScrollBar->width() : 0);
    const qreal bottom = height() - (bottomBar ? m_horizontalScrollBar->height() : 0);
    const QRectF box(QPointF(std::clamp(at.x(), 0.0, std::max(0.0, right - size.width())),
                             std::clamp(at.y(), 0.0, std::max(0.0, bottom - size.height()))),
                     size);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(opaque(m_appearance.colors.selection), 1.0));
    painter.setBrush(m_appearance.colors.background(m_appearance.colorMode));
    painter.drawRect(box.adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL));
    painter.setPen(m_appearance.colors.textColor(m_appearance.colorMode));
    painter.setFont(font());
    painter.drawText(box, Qt::AlignCenter, label);
    painter.restore();
}

// =============================================================================
// The context menu
// =============================================================================

void BookEditor::addImageActions(QMenu& menu, int position)
{
    const std::optional<ImageProperties> image =
        m_textBuffer ? editor::imageAt(*m_textBuffer, position) : std::nullopt;
    if (!image) {
        return;
    }
    // The commands of the Image menu, as there, where the application gives them
    if (std::ranges::any_of(m_contextMenuImageActions.top,
                            [](const QAction* action) { return action != nullptr; })) {
        addImageMenuCommands(menu);
    } else {
        addOwnImageActions(menu, position, *image);
    }
}

void BookEditor::addImageMenuCommands(QMenu& menu) const
{
    const ContextMenuImageActions& commands = m_contextMenuImageActions;
    appendActions(menu, commands.top);
    menu.addSeparator();
    //: The context menu of an image, as the Image menu's submenus. In Polish: Opływanie
    //: t&ekstem
    appendSubmenu(menu, tr("&Wrap Text"), commands.wrap);
    //: In Polish: Ob&róć
    appendSubmenu(menu, tr("R&otate"), commands.rotate);
    //: In Polish: &Filtr
    appendSubmenu(menu, tr("&Filter"), commands.filter);
    appendActions(menu, commands.bottom);
}

void BookEditor::addOwnImageActions(QMenu& menu, int position, const ImageProperties& image)
{
    // The windows and file pickers are the application's: their items are there when it
    // gives them
    if (isSignalConnected(QMetaMethod::fromSignal(&BookEditor::imagePropertiesAsked))) {
        //: The context menu of an image. In Polish: Właściwości &obrazu...
        disableWhileReadOnly(menu.addAction(tr("Image Pr&operties..."), this, [this, position]() {
            emit imagePropertiesAsked(position, 0);
        }));
    }
    // The window of the caption where the application gives it, else a caption at once
    if (isSignalConnected(QMetaMethod::fromSignal(&BookEditor::imageCaptionAsked))) {
        //: In Polish: Wstaw po&dpis...
        disableWhileReadOnly(menu.addAction(tr("Insert Capt&ion..."), this, [this, position]() {
            emit imageCaptionAsked(position);
        }));
    } else {
        //: In Polish: &Dodaj podpis
        disableWhileReadOnly(menu.addAction(tr("A&dd Caption"), this,
                                            [this, position]() { addImageCaption(position); }));
    }
    if (isSignalConnected(QMetaMethod::fromSignal(&BookEditor::imageFileAsked))) {
        //: In Polish: Z&mień obraz...
        QAction* change = menu.addAction(tr("C&hange Image..."), this,
                                         [this, position]() { emit imageFileAsked(position); });
        disableWhileReadOnly(change);
        change->setEnabled(change->isEnabled() && m_imageStore->hasFolder());
    }
    //: In Polish: Ro&zmiar oryginalny
    QAction* original = menu.addAction(tr("Original Si&ze"), this,
                                       [this, position]() { setImageOriginalSize(position); });
    disableWhileReadOnly(original);
    original->setEnabled(original->isEnabled() && image.unit != ImageWidthUnit::Natural);
    if (isSignalConnected(QMetaMethod::fromSignal(&BookEditor::imageSaveAsked))) {
        //: In Polish: Zapisz &jako obraz...
        QAction* save = menu.addAction(tr("Sa&ve as Image..."), this,
                                       [this, position]() { emit imageSaveAsked(position); });
        save->setEnabled(QFileInfo(imageFilePath(position)).isFile());
    }
}

}  // namespace kalahari::editor
