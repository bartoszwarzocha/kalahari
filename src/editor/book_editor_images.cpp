// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_images.cpp
/// @brief BookEditor: images of the text, Insert > Image and the commands of an image

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>

#include <QFileInfo>
#include <QHash>
#include <QScopedValueRollback>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>

namespace kalahari::editor {

namespace {

/// Narrower lines (in points) are those of a text not laid out yet: a copy is not made
/// smaller for them
constexpr double MIN_LINE_POINTS_FOR_COPY = 72.0;

/// @brief Take the cursor where a new image goes: in a paragraph of its own, never in the
///        text of a paragraph, nor between an image and its caption (at the start of a
///        paragraph a new image goes before it, else after it, after the caption of an image)
void placeInParagraphOfItsOwn(QTextCursor& cursor)
{
    const QTextBlock block = cursor.block();
    if (block.length() <= 1) {
        return;  // an empty paragraph
    }
    QTextBlock first = block;
    QTextBlock last = block;
    QTextBlock imageBlock = imageBlockOfCaption(block);
    if (!imageBlock.isValid() && hasImages(block)) {
        imageBlock = block;
    }
    if (const QTextBlock captionBlock = captionBlockOf(imageBlock); captionBlock.isValid()) {
        const bool above = captionBlock.position() < imageBlock.position();
        first = above ? captionBlock : imageBlock;
        last = above ? imageBlock : captionBlock;
    }
    if (cursor.position() == first.position()) {
        cursor.insertBlock(first.blockFormat(), first.charFormat());
        cursor.movePosition(QTextCursor::PreviousBlock);
        cursor.setBlockFormat(paragraphBlockFormat());
        cursor.setBlockCharFormat(QTextCharFormat());
    } else {
        cursor.setPosition(last.position() + last.length() - 1);
        cursor.insertBlock(paragraphBlockFormat(), QTextCharFormat());
    }
}

/// @brief A new image with the width, the wrap and the room around it of the settings, unless
///        it has them
ImageProperties withNewImageOptions(ImageProperties image,
                                    const BookEditor::NewImageOptions& options)
{
    if (options.widthPercent > 0 && image.unit == ImageWidthUnit::Natural) {
        image.unit = ImageWidthUnit::Percent;
        image.width = options.widthPercent;
    }
    if (image.wrap == ImageWrap::Inline) {
        image.wrap = options.wrap;
    }
    if (const ImageProperties plain;
        image.spaceAbove == plain.spaceAbove && image.spaceBelow == plain.spaceBelow &&
        image.spaceBeside == plain.spaceBeside) {
        image.spaceAbove = options.spaceAbove;
        image.spaceBelow = options.spaceBelow;
        image.spaceBeside = options.spaceBeside;
    }
    return image;
}

/// @brief The caption of a new image: the one the writer chose (user's test of 16.11), else a
///        numbered one under it of the label of the settings; none without
ImageCaption newImageCaption(const std::optional<ImageCaption>& caption, const QString& label)
{
    if (!caption) {
        const QString normalized = normalizedLabel(label);
        return normalized.isEmpty() ? ImageCaption{}
                                    : ImageCaption{.shown = true, .numbered = true, .label = normalized, .text = QString(), .above = false};
    }
    ImageCaption wanted = *caption;
    wanted.label = normalizedLabel(wanted.label);
    wanted.text = wanted.text.trimmed();
    wanted.shown =
        wanted.shown && (wanted.numbered ? !wanted.label.isEmpty() : !wanted.text.isEmpty());
    return wanted;
}

}  // namespace

void BookEditor::setImagesFolder(const QString& folder)
{
    const QString before = m_imageStore->folder();
    m_imageStore->setFolder(folder);
    if (m_imageStore->folder() == before || !m_textBuffer) {
        return;
    }
    if (auto* layout = layoutOf(m_textBuffer.get())) {
        layout->refreshImages();  // their files' sizes
    }
    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }
    update();
}

QString BookEditor::imagesFolder() const
{
    return m_imageStore->folder();
}

void BookEditor::moveImagesFolder(const QString& folder)
{
    const QString before = m_imageStore->folder();
    setImagesFolder(folder);
    if (before.isEmpty() || m_imageStore->folder() == before || !m_textBuffer) {
        return;
    }
    // Each file copied once; an image whose copy has another name names it (a change of the
    // text, as the image's file is part of it)
    QHash<QString, QString> adopted;
    bool changed = false;
    QTextCursor cursor(m_textBuffer.get());
    for (const int position : imagePositions(*m_textBuffer, 0, m_textBuffer->characterCount())) {
        std::optional<ImageProperties> image = editor::imageAt(*m_textBuffer, position);
        if (!image) {
            continue;
        }
        auto known = adopted.constFind(image->source);
        if (known == adopted.cend()) {
            known = adopted.insert(image->source, m_imageStore->adoptSource(before, image->source));
        }
        if (*known == image->source) {
            continue;
        }
        image->source = *known;
        cursor.setPosition(position);
        cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
        QTextCharFormat format = cursor.charFormat();
        setImage(format, *image);
        cursor.setCharFormat(format);
        changed = true;
    }
    if (changed) {
        if (auto* layout = layoutOf(m_textBuffer.get())) {
            layout->refreshImages();
        }
        if (m_renderPipeline) {
            m_renderPipeline->markAllDirty();
        }
        update();
        emit contentChanged();
    }
}

bool BookEditor::canInsertImage() const
{
    return !m_readOnly && m_imageStore->hasFolder();
}

bool BookEditor::insertImageFile(const QString& path, const std::optional<ImageCaption>& caption)
{
    if (!m_imageStore->hasFolder() || refusesChange() || !ImageStore::fileSize(path)) {
        return false;
    }
    ImageProperties image;
    image.source = m_imageStore->addFile(path, newImageCopyWidth(path));
    return !image.source.isEmpty() && insertImage(image, caption);
}

int BookEditor::newImageCopyWidth(const QString& path) const
{
    if (m_newImageOptions.maxDpi <= 0 || !m_textBuffer) {
        return 0;
    }
    const std::optional<QSize> pixels = ImageStore::fileSize(path);
    const auto* layout = layoutOf(m_textBuffer.get());
    if (!pixels || pixels->width() <= 0 || layout == nullptr || layout->pixelsPerPoint() <= 0.0) {
        return 0;
    }
    // The width the image gets in the lines at the cursor: the settings' share of them, else
    // its file's own, at most theirs
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    const double line = layout->imageLineWidth(block) / layout->pixelsPerPoint();
    if (!block.isValid() || line < MIN_LINE_POINTS_FOR_COPY) {
        return 0;  // not laid out yet: the copy is the file
    }
    const double natural = pixels->width() * POINTS_PER_INCH / IMAGE_PIXELS_PER_INCH;
    const double shown = m_newImageOptions.widthPercent > 0
                             ? line * std::min(m_newImageOptions.widthPercent, 100) / 100.0
                             : std::min(natural, line);
    const int wanted = static_cast<int>(std::ceil(shown * m_newImageOptions.maxDpi / POINTS_PER_INCH));
    return wanted > 0 && wanted < pixels->width() ? wanted : 0;
}

bool BookEditor::insertPicture(const QImage& picture)
{
    if (!m_imageStore->hasFolder() || picture.isNull() || refusesChange()) {
        return false;
    }
    ImageProperties image;
    image.source = m_imageStore->addPicture(picture, QStringLiteral("image"));
    return !image.source.isEmpty() && insertImage(image);
}

bool BookEditor::insertImage(const ImageProperties& image,
                             const std::optional<ImageCaption>& caption)
{
    if (image.source.isEmpty() || refusesChange()) {
        return false;
    }
    ensureDocument();
    QTextDocument* document = m_textBuffer.get();

    // One undo step: undone, it brings back the cursor and the selection it was made with;
    // redone, the image selected
    const StepCursor before{.cursor = m_cursorPosition, .selection = m_selection};
    QTextCursor step(document);
    step.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem([this, before] { m_stepCursor = before; }));
    QTextCursor cursor = createCursor(document, m_cursorPosition);
    bool replacing = false;
    AnnotationList fragments;
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
        replacing = cursor.hasSelection();
        if (replacing) {
            fragments = removeForReplacement(cursor);  // next to an object: a new paragraph
        }
    } else {
        leaveObject(cursor);  // never in the block of a line or a break
    }

    // In a paragraph of its own, aligned as the settings say
    placeInParagraphOfItsOwn(cursor);
    QTextBlockFormat aligned;
    aligned.setAlignment(m_newImageOptions.alignment);
    cursor.mergeBlockFormat(aligned);

    // No formatting of its own: only the fragments of annotations and the link of its place
    const QTextCharFormat place = insertionFormat(cursor);
    QTextCharFormat format =
        imageCharFormat(normalizedImage(withNewImageOptions(image, m_newImageOptions)));
    setAnnotations(format, replacing ? fragments : annotationsOf(place));
    setLinkAddress(format, linkAddressOf(place));
    const int position = cursor.position();
    cursor.insertText(QString(QChar::ObjectReplacementCharacter), format);

    const ImageCaption wanted = newImageCaption(caption, m_newImageOptions.captionLabel);
    QTextCursor imagePlace(document);  // moves with a caption written above the image
    imagePlace.setPosition(position);
    if (wanted.shown) {
        QTextCursor captionCursor(document);
        const QTextBlock captionBlock =
            newCaptionBlock(captionCursor, cursor.block(), wanted.above);
        writeCaption(captionCursor, captionBlock, wanted, ImageCaption{});
    }
    const int imagePosition = imagePlace.position();
    const SelectionRange selected{.start = absoluteToCursorPosition(document, imagePosition),
                                  .end = absoluteToCursorPosition(document, imagePosition + 1)};
    document->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = selected.end, .selection = selected}] {
            m_stepCursor = state;
        }));
    step.endEditBlock();
    m_learnableChange.reset();

    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }
    finishEdit(cursor);
    selectImage(imagePosition);
    return true;
}

std::optional<int> BookEditor::selectedImage() const
{
    if (!m_textBuffer || !hasSelection()) {
        return std::nullopt;
    }
    const SelectionRange sel = m_selection.normalized();
    const int from = calculateAbsolutePosition(sel.start);
    const int to = calculateAbsolutePosition(sel.end);
    if (to - from != 1 || !editor::imageAt(*m_textBuffer, from)) {
        return std::nullopt;
    }
    return from;
}

std::optional<int> BookEditor::imagePositionAt(const QPointF& widgetPos) const
{
    if (!m_textBuffer || !m_renderPipeline) {
        return std::nullopt;
    }
    const CursorPosition place = positionFromPoint(widgetPos);
    const QTextBlock block = m_textBuffer->findBlockByNumber(place.paragraph);
    if (!block.isValid()) {
        return std::nullopt;
    }
    // The point is nearest to a place next to the image: before it or after it
    for (const int offset : {place.offset - 1, place.offset}) {
        if (offset < 0 || offset >= block.length() - 1) {
            continue;
        }
        const int position = block.position() + offset;
        if (const std::optional<QRectF> rect = imageRect(position); rect && rect->contains(widgetPos)) {
            return position;
        }
    }
    return std::nullopt;
}

void BookEditor::selectImage(int position)
{
    if (!m_textBuffer || !editor::imageAt(*m_textBuffer, position)) {
        return;
    }
    const CursorPosition start = absoluteToCursorPosition(m_textBuffer.get(), position);
    const CursorPosition end = absoluteToCursorPosition(m_textBuffer.get(), position + 1);
    m_selectionAnchor = start;
    setCursorPosition(end);
    setSelection({.start = start, .end = end});
    update();
}

std::optional<QRectF> BookEditor::imageRect(int position) const
{
    if (!m_textBuffer || !m_renderPipeline) {
        return std::nullopt;
    }
    auto* layout = layoutOf(m_textBuffer.get());
    const QTextBlock block = m_textBuffer->findBlock(position);
    if (layout == nullptr || !block.isValid() || !editor::imageAt(*m_textBuffer, position)) {
        return std::nullopt;
    }
    KalahariTextDocumentLayout::blockLayout(block);  // its lines, laid out first if waiting
    const std::optional<QRectF> local = layout->imageRect(position);
    if (!local) {
        return std::nullopt;
    }
    return m_renderPipeline->paragraphRectToWidget(static_cast<size_t>(block.blockNumber()), *local);
}

bool BookEditor::setImageProperties(int position, const ImageProperties& image)
{
    if (!m_textBuffer || image.source.isEmpty()) {
        return false;
    }
    const std::optional<ImageProperties> old = editor::imageAt(*m_textBuffer, position);
    const ImageProperties changed = normalizedImage(image);
    if (!old || *old == changed || refusesChange()) {
        return false;
    }
    QTextDocument* document = m_textBuffer.get();

    // One undo step, the image selected before and after it
    const StepCursor before{.cursor = m_cursorPosition, .selection = m_selection};
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem([this, before] { m_stepCursor = before; }));
    cursor.setPosition(position);
    cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
    QTextCharFormat format = cursor.charFormat();
    setImage(format, changed);
    cursor.setCharFormat(format);
    const SelectionRange selected{.start = absoluteToCursorPosition(document, position),
                                  .end = absoluteToCursorPosition(document, position + 1)};
    document->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = selected.end, .selection = selected}] {
            m_stepCursor = state;
        }));
    cursor.endEditBlock();
    m_learnableChange.reset();

    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }
    update();
    emit contentChanged();
    emit paragraphModified(selected.start.paragraph);
    selectImage(position);
    return true;
}

bool BookEditor::setImageOriginalSize(int position)
{
    std::optional<ImageProperties> image =
        m_textBuffer ? editor::imageAt(*m_textBuffer, position) : std::nullopt;
    if (!image) {
        return false;
    }
    image->unit = ImageWidthUnit::Natural;
    image->width = 0.0;
    image->height = 0.0;
    return setImageProperties(position, *image);
}

bool BookEditor::changeImageFile(int position, const QString& path)
{
    std::optional<ImageProperties> image =
        m_textBuffer ? editor::imageAt(*m_textBuffer, position) : std::nullopt;
    if (!image || !m_imageStore->hasFolder() || refusesChange() || !ImageStore::fileSize(path)) {
        return false;
    }
    const QString source = m_imageStore->addFile(path);
    if (source.isEmpty()) {
        return false;
    }
    // The same picture (its own file, or a copy of it): nothing to change
    if (source == image->source) {
        return true;
    }
    image->source = source;
    return setImageProperties(position, *image);
}

bool BookEditor::addImageCaption(int position)
{
    if (!m_textBuffer || !editor::imageAt(*m_textBuffer, position)) {
        return false;
    }
    QTextDocument* document = m_textBuffer.get();
    const QTextBlock block = document->findBlock(position);
    if (const QTextBlock caption = captionBlockOf(block); caption.isValid()) {
        // The caption it has: the cursor at its end
        clearSelection();
        const CursorPosition end{.paragraph = caption.blockNumber(), .offset = caption.length() - 1};
        m_selectionAnchor = end;
        setCursorPosition(end);
        update();
        return true;
    }
    if (refusesChange()) {
        return false;
    }

    // A new paragraph in the style Caption after the image's, in the middle as the image
    // (a caption is centered by its style; the image's paragraph may be aligned otherwise)
    const StepCursor before{.cursor = m_cursorPosition, .selection = m_selection};
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem([this, before] { m_stepCursor = before; }));
    cursor.setPosition(block.position() + block.length() - 1);
    QTextBlockFormat captionFormat = paragraphBlockFormat();
    setParagraphStyle(captionFormat, QLatin1String(CAPTION_STYLE_ID));
    if (const Qt::Alignment own = ownAlignment(block.blockFormat()); own) {
        captionFormat.setAlignment(own);
    }
    cursor.insertBlock(captionFormat, QTextCharFormat());
    const CursorPosition after = absoluteToCursorPosition(document, cursor.position());
    document->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = after, .selection = {}}] { m_stepCursor = state; }));
    cursor.endEditBlock();
    m_learnableChange.reset();

    clearSelection();
    m_selectionAnchor = after;
    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }
    finishEdit(cursor);
    return true;
}

std::optional<QString> BookEditor::imageCaption(int position) const
{
    if (!m_textBuffer || !editor::imageAt(*m_textBuffer, position)) {
        return std::nullopt;
    }
    const QTextBlock caption = captionBlockOf(m_textBuffer->findBlock(position));
    if (!caption.isValid()) {
        return std::nullopt;
    }
    return caption.text();
}

QString BookEditor::imageFilePath(int position) const
{
    const std::optional<ImageProperties> image =
        m_textBuffer ? editor::imageAt(*m_textBuffer, position) : std::nullopt;
    return image ? m_imageStore->filePath(image->source) : QString();
}

std::optional<ImagePropertiesData> BookEditor::imagePropertiesData(int position) const
{
    const std::optional<ImageProperties> image =
        m_textBuffer ? editor::imageAt(*m_textBuffer, position) : std::nullopt;
    if (!image) {
        return std::nullopt;
    }
    ImagePropertiesData propertiesData;
    propertiesData.position = position;
    propertiesData.image = *image;
    propertiesData.filePath = m_imageStore->filePath(image->source);
    if (const std::optional<QSize> pixels = m_imageStore->pixelSize(image->source)) {
        propertiesData.filePixels = *pixels;
        propertiesData.fileBytes = QFileInfo(propertiesData.filePath).size();
    }
    // The widths in points, as the layout measures them
    const auto* layout = layoutOf(m_textBuffer.get());
    if (layout != nullptr && layout->pixelsPerPoint() > 0.0) {
        const QTextBlock block = m_textBuffer->findBlock(position);
        const QMarginsF frame = layout->imageFrameMargins(*image);
        propertiesData.lineWidth = layout->imageLineWidth(block) / layout->pixelsPerPoint();
        const qreal box = layout->imageSize(block, *image).width();
        propertiesData.shownWidth = (box - frame.left() - frame.right()) / layout->pixelsPerPoint();
    }
    // Its caption, and the number it has or would get
    propertiesData.canWrap = holdsImageAlone(m_textBuffer->findBlock(position));
    propertiesData.caption = imageCaptionOf(position).value_or(ImageCaption{});
    if (!propertiesData.caption.label.isEmpty()) {
        propertiesData.captionNumber = captionNumberAt(position, propertiesData.caption.label);
    }
    return propertiesData;
}

bool BookEditor::setImagePropertiesData(const ImagePropertiesData& propertiesData)
{
    const std::optional<ImageProperties> old =
        m_textBuffer ? editor::imageAt(*m_textBuffer, propertiesData.position) : std::nullopt;
    if (!old || refusesChange()) {
        return false;
    }
    ImageProperties image = propertiesData.image;
    if (!propertiesData.newFile.isEmpty() && !takeNewPicture(propertiesData, image)) {
        return false;
    }
    const int position = propertiesData.position;
    const std::optional<ImageCaption> caption = imageCaptionOf(position);
    ImageCaption wanted = propertiesData.caption;
    if (caption && !wanted.shown && !caption->shown) {
        wanted = *caption;  // none, and none wanted
    }
    // Nothing changed: no step of Undo, and nothing went wrong
    const bool imageChanges = normalizedImage(image) != *old;
    const bool captionChanges =
        caption && wanted != *caption && mayChangeCaption(position, *caption, wanted);
    if (!imageChanges && !captionChanges) {
        return true;
    }
    return changeImage(position, imageChanges ? std::optional(image) : std::nullopt,
                       captionChanges ? std::optional(wanted) : std::nullopt);
}

bool BookEditor::takeNewPicture(const ImagePropertiesData& propertiesData, ImageProperties& image)
{
    // Its file copied in first, its own size unless the size stays
    if (!m_imageStore->hasFolder() || !ImageStore::fileSize(propertiesData.newFile)) {
        return false;
    }
    const QString source = m_imageStore->addFile(propertiesData.newFile);
    if (source.isEmpty()) {
        return false;
    }
    image.source = source;
    if (!propertiesData.keepSizeAndCrop) {
        image.unit = ImageWidthUnit::Natural;
        image.width = 0.0;
        image.height = 0.0;
        image.crop = ImageCrop{};
    }
    return true;
}

bool BookEditor::mayChangeCaption(int position, const ImageCaption& caption,
                                  const ImageCaption& wanted)
{
    // Its number goes, and cross-references name it: asked first
    if (!caption.shown || !caption.numbered || (wanted.shown && wanted.numbered)) {
        return true;
    }
    const QTextBlock block = captionBlockOf(m_textBuffer->findBlock(position));
    return !block.isValid() || confirmCaptionRemoval(block);
}

bool BookEditor::changeImage(int position, const std::optional<ImageProperties>& image,
                             const std::optional<ImageCaption>& caption)
{
    // One step of Undo: the image, then its caption (which may move the image's place)
    QTextDocument* document = m_textBuffer.get();
    QTextCursor step(document);
    step.beginEditBlock();
    QTextCursor imagePlace(document);
    imagePlace.setPosition(position);
    bool done = !image || setImageProperties(position, *image);
    if (done && caption) {
        const QScopedValueRollback<bool> asked(m_captionRemovalAsked, true);
        done = setImageCaption(position, *caption);
    }
    step.endEditBlock();
    if (done) {
        selectImage(imagePlace.position());
    }
    return done;
}

bool BookEditor::setImageLayoutWidth(int position, qreal width)
{
    const std::optional<ImageProperties> image =
        m_textBuffer ? editor::imageAt(*m_textBuffer, position) : std::nullopt;
    auto* layout = layoutOf(m_textBuffer.get());
    if (!image || layout == nullptr || !(width > 0.0)) {
        return false;
    }
    return setImageProperties(
        position, layout->imageOfWidth(m_textBuffer->findBlock(position), *image, width));
}

}  // namespace kalahari::editor
