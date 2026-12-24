// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_captions.cpp
/// @brief BookEditor: numbered captions of images, cross-references and the list of figures

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_tables.h>

#include <QScopedValueRollback>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextTable>
#include <QTimer>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The first image of a block; std::nullopt: none
std::optional<int> firstImageOf(const QTextDocument& document, const QTextBlock& block)
{
    if (!block.isValid()) {
        return std::nullopt;
    }
    const std::vector<int> images =
        imagePositions(document, block.position(), block.position() + block.length() - 1);
    return images.empty() ? std::nullopt : std::optional<int>(images.front());
}

/// The text of [from, to) of a block as it is shown: its fields as their text, without
/// images and objects
QString shownText(const QTextBlock& block, int from, int to, const FieldTextOf& fieldText)
{
    QString text;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        const int start = std::max(from, fragment.position());
        const int end = std::min(to, fragment.position() + fragment.length());
        if (start >= end) {
            continue;
        }
        const QTextCharFormat format = fragment.charFormat();
        const QString part = fragment.text().mid(start - fragment.position(), end - start);
        if (isFieldFormat(format)) {
            for (int i = 0; i < part.size(); ++i) {
                text += fieldText(start + i, format).text;
            }
        } else if (format.objectType() == QTextFormat::NoObject) {
            text += part;
        }
    }
    return text.replace(QChar::LineSeparator, QLatin1Char(' '));
}

/// The text a caption is written with: one line, without the spaces at its ends
QString captionTextOf(const QString& text)
{
    QString line = text;
    line.replace(QLatin1Char('\n'), QLatin1Char(' '))
        .replace(QLatin1Char('\r'), QLatin1Char(' '))
        .replace(QChar::LineSeparator, QLatin1Char(' '))
        .replace(QChar::ParagraphSeparator, QLatin1Char(' '))
        .remove(QChar::ObjectReplacementCharacter);
    return line.trimmed();
}

/// The ids of the numbers of the texts around a document
QSet<QString> contextCaptionIds(const CaptionContext& context)
{
    QSet<QString> ids;
    for (const std::vector<BookCaption>* captions : {&context.before, &context.after}) {
        for (const BookCaption& caption : *captions) {
            ids.insert(caption.id);
        }
    }
    return ids;
}

/// The ids every number of the book has: the document's and those of the texts around it
QSet<QString> bookCaptionIds(const QTextDocument& document, const CaptionContext& context)
{
    QSet<QString> ids = captionIds(document);
    ids.unite(contextCaptionIds(context));
    return ids;
}

/// The caption as it is written: its label normalized, its text on one line, not numbered
/// without a label (a number counts a label)
ImageCaption writtenCaption(const ImageCaption& caption)
{
    ImageCaption written = caption;
    written.label = normalizedLabel(written.label);
    written.text = captionTextOf(written.text);
    if (written.numbered && written.label.isEmpty()) {
        written.numbered = false;
    }
    return written;
}

/// Whether @p wanted asks for nothing @p current does not show already: both hidden, or both
/// shown alike
bool sameCaption(const ImageCaption& wanted, const ImageCaption& current)
{
    if (!wanted.shown || !current.shown) {
        return !wanted.shown && !current.shown;
    }
    const bool sameLabel = !wanted.numbered || wanted.label == current.label;
    return wanted.numbered == current.numbered && wanted.above == current.above &&
           wanted.text == current.text && sameLabel;
}

/// The caption's block of the image (@p table false) or the table at @p position
QTextBlock captionBlockAt(const QTextDocument& document, int position, bool table)
{
    if (!table) {
        return captionBlockOf(document.findBlock(position));
    }
    const QTextTable* own = tableAt(document, position);
    return own != nullptr ? captionBlockOfTable(*own) : QTextBlock();
}

/// The caption numbers pasted, by their characters
using PastedNumbers = std::vector<std::pair<int, CaptionNumberField>>;

/// Add the caption numbers of a paragraph: those from @p from to @p to (the pasted part) to
/// @p pasted, the ids of the others to @p taken
void addCaptionNumbers(const QTextBlock& block, int from, int to, PastedNumbers& pasted,
                       QSet<QString>& taken)
{
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const std::optional<CaptionNumberField> number =
            fragment.isValid() ? captionNumberOf(fragment.charFormat()) : std::nullopt;
        if (!number) {
            continue;
        }
        const int start = fragment.position();
        const int end = start + fragment.length();
        if (start < from || end > to) {
            taken.insert(number->id);  // a character of it outside the pasted part
        }
        for (int position = std::max(start, from); position < std::min(end, to); ++position) {
            pasted.emplace_back(position, *number);
        }
    }
}

/// When a heading stands right before the cursor: at the start of a paragraph after a
/// heading, or at the end of a heading
bool followsHeading(const QTextCursor& cursor)
{
    const QTextBlock block = cursor.block();
    const bool atStart = cursor.positionInBlock() == 0;
    const QTextBlock before = atStart ? block.previous() : block;
    return before.isValid() && headingLevelOf(paragraphStyleOf(before.blockFormat())) > 0 &&
           (atStart || cursor.positionInBlock() == block.length() - 1);
}

/// Insert the heading of a list of figures at the cursor: before the paragraph when the cursor
/// is at its start, else after its text or in place of an empty paragraph; the cursor where
/// the list goes, in a paragraph of @p nextFormat after the heading
void insertListHeading(QTextCursor& cursor, const QString& heading,
                       const QTextBlockFormat& nextFormat)
{
    QTextBlockFormat headingFormat = paragraphBlockFormat();
    setParagraphStyle(headingFormat, headingStyleId(2));
    const QTextBlock block = cursor.block();
    if (block.length() > 1 && cursor.positionInBlock() == 0) {
        // Before the paragraph: the heading, then the list at the paragraph's start
        cursor.insertBlock(block.blockFormat(), block.charFormat());
        cursor.movePosition(QTextCursor::PreviousBlock);
        cursor.setBlockFormat(headingFormat);
        cursor.setBlockCharFormat(QTextCharFormat());
        cursor.insertText(heading, QTextCharFormat());
        cursor.movePosition(QTextCursor::NextBlock);
        return;
    }
    if (block.length() > 1) {
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock(headingFormat, QTextCharFormat());
    } else {
        cursor.setBlockFormat(headingFormat);
    }
    cursor.insertText(heading, QTextCharFormat());
    cursor.insertBlock(nextFormat, QTextCharFormat());
}

}  // namespace

// =============================================================================
// The numbers in the book
// =============================================================================

void BookEditor::setCaptionContext(const CaptionContext& context)
{
    m_captionContext = context;
    if (KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get())) {
        layout->setCaptionContext(context);
    }
}

const CaptionContext& BookEditor::captionContext() const
{
    return m_captionContext;
}

const CaptionNumbers& BookEditor::captionNumbers() const
{
    static const CaptionNumbers none;
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    return layout != nullptr ? layout->captionNumbers() : none;
}

std::vector<CaptionEntry> BookEditor::captionEntries() const
{
    std::vector<CaptionEntry> entries;
    for (const BookCaption& caption : captionNumbers().own()) {
        entries.push_back({.id = caption.id,
                           .label = caption.label,
                           .pieces = caption.pieces,
                           .position = caption.position});
    }
    return entries;
}

void BookEditor::checkCaptionsSoon()
{
    // Once after the edits of a step (an undo step of many changes is one check)
    if (m_captionsCheckPending) {
        return;
    }
    m_captionsCheckPending = true;
    QTimer::singleShot(0, this, [this]() {
        m_captionsCheckPending = false;
        std::vector<CaptionEntry> entries = captionEntries();
        // Their places move as the text before them changes: only what they are counts
        for (CaptionEntry& entry : entries) {
            entry.position = -1;
        }
        if (entries != m_shownCaptions) {
            m_shownCaptions = std::move(entries);
            emit captionsChanged();
        }
    });
}

int BookEditor::crossReferenceCount(const QSet<QString>& ids) const
{
    if (!m_textBuffer || ids.isEmpty()) {
        return 0;
    }
    int count = 0;
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid()) {
                continue;
            }
            if (const std::optional<CrossReference> reference = crossReferenceOf(fragment.charFormat());
                reference && ids.contains(reference->target)) {
                count += fragment.length();
            }
        }
    }
    return count;
}

// =============================================================================
// The caption of an image
// =============================================================================

std::optional<int> BookEditor::captionTargetImage() const
{
    if (!m_textBuffer) {
        return std::nullopt;
    }
    if (const std::optional<int> selected = selectedImage()) {
        return selected;
    }
    if (hasSelection()) {
        return std::nullopt;
    }
    const QTextDocument& document = *m_textBuffer;
    const QTextBlock block = document.findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return std::nullopt;
    }
    // Just before the cursor, then in the cursor's paragraph
    const int position = block.position() + m_cursorPosition.offset;
    if (m_cursorPosition.offset > 0 && editor::imageAt(document, position - 1)) {
        return position - 1;
    }
    if (const std::optional<int> image = firstImageOf(document, block)) {
        return image;
    }
    // The cursor in a caption: its image
    return firstImageOf(document, imageBlockOfCaption(block));
}

std::optional<ImageCaption> BookEditor::imageCaptionOf(int position) const
{
    if (!m_textBuffer || !editor::imageAt(*m_textBuffer, position)) {
        return std::nullopt;
    }
    return captionOfBlock(captionBlockOf(m_textBuffer->findBlock(position)));
}

std::optional<int> BookEditor::captionTargetTable() const
{
    if (!m_textBuffer) {
        return std::nullopt;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    const QTextTable* table = tableOf(block);
    if (table == nullptr) {
        table = tableOfCaption(block);
    }
    return table != nullptr ? std::optional<int>(table->firstPosition()) : std::nullopt;
}

std::optional<ImageCaption> BookEditor::tableCaptionOf(int position) const
{
    const QTextTable* table = m_textBuffer ? tableAt(*m_textBuffer, position) : nullptr;
    if (table == nullptr) {
        return std::nullopt;
    }
    return captionOfBlock(captionBlockOfTable(*table));
}

ImageCaption BookEditor::captionOfBlock(const QTextBlock& block) const
{
    ImageCaption caption;
    if (!block.isValid()) {
        return caption;
    }
    caption.shown = true;
    caption.above = isCaptionAbove(block.blockFormat());
    const CaptionParts parts = captionParts(block);
    caption.numbered = parts.numberAt >= 0;
    caption.label = parts.number.label;
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    const CaptionNumbers& numbers = captionNumbers();
    caption.text = captionTextOf(shownText(
        block, parts.textAt, block.position() + block.length() - 1,
        [layout, &numbers](int at, const QTextFormat& format) {
            return layout != nullptr ? layout->fieldText(at, format) : numbers.fieldText(at, format);
        }));
    return caption;
}

QString BookEditor::captionNumberAt(int position, const QString& label) const
{
    if (!m_textBuffer) {
        return {};
    }
    const QTextBlock imageBlock = m_textBuffer->findBlock(position);
    return captionNumberIn(captionBlockOf(imageBlock), imageBlock.position(), label);
}

QString BookEditor::tableCaptionNumberAt(int position, const QString& label) const
{
    const QTextTable* table = m_textBuffer ? tableAt(*m_textBuffer, position) : nullptr;
    if (table == nullptr) {
        return {};
    }
    return captionNumberIn(captionBlockOfTable(*table), table->firstPosition(), label);
}

QString BookEditor::captionNumberIn(const QTextBlock& caption, int place, const QString& label) const
{
    const CaptionNumbers& numbers = captionNumbers();
    const CaptionParts parts = caption.isValid() ? captionParts(caption) : CaptionParts{};
    if (parts.numberAt >= 0 && parts.number.label == label) {
        return numbers.fieldText(parts.numberAt, captionNumberCharFormat(parts.numberAt)).text;
    }

    // The number it would get: after the captions of the label before it
    const CaptionNumbering numbering = m_captionContext.numberingOf(label);
    int counted = 0;
    if (const auto given = m_captionContext.counted.constFind(label);
        given != m_captionContext.counted.cend()) {
        counted = *given;
    } else if (!numbering.perChapter) {
        counted = static_cast<int>(std::count_if(
            m_captionContext.before.begin(), m_captionContext.before.end(),
            [&label](const BookCaption& before) { return before.label == label; }));
    }
    if (caption.isValid() && isCaptionAbove(caption.blockFormat())) {
        place = caption.position();
    }
    for (const BookCaption& own : numbers.own()) {
        if (own.label == label && own.position < place && own.position != parts.numberAt) {
            ++counted;
        }
    }
    return captionNumberText(counted + 1, numbering, m_captionContext.chapter);
}

QTextCharFormat BookEditor::captionNumberCharFormat(int position) const
{
    QTextCursor cursor(m_textBuffer.get());
    cursor.setPosition(position);
    cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
    return cursor.charFormat();
}

bool BookEditor::confirmCaptionRemoval(const QTextBlock& caption)
{
    const QStringList ids = captionIdsOf(caption);
    return ids.isEmpty() || m_captionRemovalAsked || !m_confirmCaptionRemoval ||
           m_confirmCaptionRemoval(ids);
}

bool BookEditor::setImageCaption(int position, const ImageCaption& caption)
{
    return setCaptionOf(position, false, caption);
}

bool BookEditor::setTableCaption(int position, const ImageCaption& caption)
{
    return setCaptionOf(position, true, caption);
}

bool BookEditor::setCaptionOf(int position, bool table, const ImageCaption& caption)
{
    const std::optional<ImageCaption> current =
        table ? tableCaptionOf(position) : imageCaptionOf(position);
    if (!current) {
        return false;
    }
    const ImageCaption wanted = writtenCaption(caption);
    if (sameCaption(wanted, *current)) {
        return true;
    }
    if (refusesChange()) {
        return false;
    }
    const QTextBlock block = captionBlockAt(*m_textBuffer, position, table);
    // Its number goes: the cross-references to it would show "?"
    if (block.isValid() && (!wanted.shown || !wanted.numbered) && !confirmCaptionRemoval(block)) {
        return false;
    }
    replaceCaption(position, table, block, wanted, *current);
    return true;
}

QTextBlock BookEditor::insertCaptionBlockAt(QTextCursor& cursor, const QTextCursor& target,
                                            bool table, const QTextBlockFormat& format,
                                            const QTextCharFormat& charFormat, bool above)
{
    if (!table) {
        return insertCaptionBlock(cursor, target.block(), format, charFormat, above);
    }
    const QTextTable* own = tableAt(*m_textBuffer, target.position());
    return own != nullptr ? insertTableCaptionBlock(cursor, *own, format, charFormat, above)
                          : QTextBlock();
}

QTextBlock BookEditor::shownCaptionBlock(QTextCursor& cursor, const QTextCursor& target,
                                         const QTextBlock& block, bool table, bool above)
{
    if (block.isValid() && isCaptionAbove(block.blockFormat()) == above) {
        return block;
    }
    if (block.isValid()) {
        // On the other side: the paragraph moves, with its formatting
        QTextCursor content(m_textBuffer.get());
        content.setPosition(block.position());
        content.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
        const QTextDocumentFragment fragment = content.selection();
        QTextBlockFormat format = block.blockFormat();
        setCaptionAbove(format, above);
        const QTextCharFormat blockCharFormat = block.charFormat();
        removeBlock(cursor, block);
        insertCaptionBlockAt(cursor, target, table, format, blockCharFormat, above);
        cursor.insertFragment(fragment);
        return cursor.block();
    }
    if (!table) {
        return newCaptionBlock(cursor, target.block(), above);
    }
    QTextBlockFormat format = paragraphBlockFormat();
    setParagraphStyle(format, QLatin1String(CAPTION_STYLE_ID));
    setCaptionAbove(format, above);
    return insertCaptionBlockAt(cursor, target, true, format, QTextCharFormat(), above);
}

void BookEditor::replaceCaption(int position, bool table, const QTextBlock& block,
                                const ImageCaption& wanted, const ImageCaption& current)
{
    QTextDocument* document = m_textBuffer.get();
    // One undo step: undone, it brings back the cursor and the selection it was made with
    const StepCursor before{.cursor = m_cursorPosition, .selection = m_selection};
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem([this, before] { m_stepCursor = before; }));
    QTextCursor target(document);  // follows the image or the table as the text before it changes
    target.setPosition(position);

    if (!wanted.shown) {
        removeBlock(cursor, block);
        cursor.setPosition(table ? target.position() : target.position() + 1);
    } else {
        const QTextBlock shown = shownCaptionBlock(cursor, target, block, table, wanted.above);
        writeCaption(cursor, shown, wanted, current);
        cursor.setPosition(shown.position() + shown.length() - 1);
    }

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
}

QTextBlock BookEditor::newCaptionBlock(QTextCursor& cursor, const QTextBlock& imageBlock, bool above)
{
    QTextBlockFormat format = paragraphBlockFormat();
    setParagraphStyle(format, QLatin1String(CAPTION_STYLE_ID));
    if (const Qt::Alignment own = ownAlignment(imageBlock.blockFormat()); own) {
        format.setAlignment(own);  // as the image (the style centers a caption)
    }
    setCaptionAbove(format, above);
    return insertCaptionBlock(cursor, imageBlock, format, QTextCharFormat(), above);
}

QTextBlock BookEditor::insertCaptionBlock(QTextCursor& cursor, const QTextBlock& imageBlock,
                                          const QTextBlockFormat& format,
                                          const QTextCharFormat& charFormat, bool above)
{
    if (!above) {
        // After the image's paragraph
        cursor.setPosition(imageBlock.position() + imageBlock.length() - 1);
        cursor.insertBlock(format, charFormat);
        return cursor.block();
    }
    // Before it: the image's paragraph goes on in a block of its own, with its formats, and
    // the one left before it becomes the caption
    const QTextBlockFormat imageFormat = imageBlock.blockFormat();
    const QTextCharFormat imageCharFormat = imageBlock.charFormat();
    cursor.setPosition(imageBlock.position());
    cursor.insertBlock(imageFormat, imageCharFormat);
    QTextCursor caption(cursor.block().previous());
    caption.setBlockFormat(format);
    caption.setBlockCharFormat(charFormat);
    cursor.setPosition(caption.block().position());
    return caption.block();
}

QTextBlock BookEditor::insertTableCaptionBlock(QTextCursor& cursor, const QTextTable& table,
                                               const QTextBlockFormat& format,
                                               const QTextCharFormat& charFormat, bool above)
{
    // An empty paragraph the table needs on that side (at the start or the end of the text,
    // between two tables) becomes the caption; at the end of the text a paragraph stays
    // after the caption to write on
    const QTextBlock beside = above ? table.firstCursorPosition().block().previous()
                                    : table.lastCursorPosition().block().next();
    if (beside.length() == 1 && !canRemoveBlock(beside) && (above || beside.next().isValid())) {
        cursor.setPosition(beside.position());
        cursor.setBlockFormat(format);
        cursor.setBlockCharFormat(charFormat);
        return cursor.block();
    }
    if (above) {
        // After the paragraph before the table
        cursor.setPosition(beside.position() + beside.length() - 1);
        cursor.insertBlock(format, charFormat);
        return cursor.block();
    }
    // Before the paragraph after it: that paragraph goes on in a block of its own, with its
    // formats, and the one left right after the table becomes the caption
    const QTextBlockFormat besideFormat = beside.blockFormat();
    const QTextCharFormat besideCharFormat = beside.charFormat();
    cursor.setPosition(beside.position());
    cursor.insertBlock(besideFormat, besideCharFormat);
    QTextCursor caption(cursor.block().previous());
    caption.setBlockFormat(format);
    caption.setBlockCharFormat(charFormat);
    cursor.setPosition(caption.block().position());
    return caption.block();
}

void BookEditor::writeCaption(QTextCursor& cursor, const QTextBlock& block,
                              const ImageCaption& wanted, const ImageCaption& current)
{
    const CaptionParts parts = captionParts(block);
    const int end = block.position() + block.length() - 1;

    // The text after the number: written anew only when it changed (its formatting stays)
    if (wanted.text != current.text || !current.shown) {
        cursor.setPosition(parts.textAt);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        const QTextCharFormat format = insertionFormat(cursor);
        cursor.removeSelectedText();
        cursor.insertText(wanted.text, format);
    }

    // The label and the number before it: "Figure 3. " (a number keeps its id)
    cursor.setPosition(block.position());
    cursor.setPosition(parts.textAt, QTextCursor::KeepAnchor);
    QTextCursor place(cursor.document());
    place.setPosition(block.position());
    QTextCharFormat textFormat = insertionFormat(place);
    clearField(textFormat);
    cursor.removeSelectedText();
    if (!wanted.numbered) {
        return;
    }
    CaptionNumberField number = parts.number;
    if (number.id.isEmpty()) {
        number.id = newCaptionId(bookCaptionIds(*cursor.document(), m_captionContext));
    }
    number.label = wanted.label;
    QTextCharFormat numberFormat = textFormat;
    setCaptionNumber(numberFormat, number);
    cursor.insertText(wanted.label + QLatin1Char(' '), textFormat);
    cursor.insertText(QString(QChar::ObjectReplacementCharacter), numberFormat);
    cursor.insertText(wanted.text.isEmpty() ? QStringLiteral(".") : QStringLiteral(". "),
                      textFormat);
}

bool BookEditor::removeImageWithCaption(int position)
{
    if (!m_textBuffer || !editor::imageAt(*m_textBuffer, position) || refusesChange()) {
        return false;
    }
    QTextDocument* document = m_textBuffer.get();
    const QTextBlock caption = captionBlockOf(document->findBlock(position));
    if (!caption.isValid()) {
        return false;
    }
    if (!confirmCaptionRemoval(caption)) {
        return true;  // the writer kept it
    }

    // One undo step: the image and its caption; the cursor where the image was
    const StepCursor before{.cursor = m_cursorPosition, .selection = m_selection};
    QTextCursor cursor(document);
    cursor.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem([this, before] { m_stepCursor = before; }));
    QTextCursor image(document);  // follows the image as the caption before it goes
    image.setPosition(position);
    removeBlock(cursor, caption);
    cursor.setPosition(image.position());
    cursor.setPosition(image.position() + 1, QTextCursor::KeepAnchor);
    removeKeepingAnnotations(cursor);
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

// =============================================================================
// Cross-references and the list of figures
// =============================================================================

bool BookEditor::insertCrossReference(const CrossReference& reference)
{
    if (reference.target.isEmpty() || refusesChange()) {
        return false;
    }
    ensureDocument();
    QTextDocument* document = m_textBuffer.get();

    // One undo step with the selection it replaces
    const StepCursor before{.cursor = m_cursorPosition, .selection = m_selection};
    QTextCursor step(document);
    step.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem([this, before] { m_stepCursor = before; }));
    QTextCursor cursor = createCursor(document, m_cursorPosition);
    AnnotationList fragments;
    bool replacing = false;
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
        replacing = cursor.hasSelection();
        if (replacing) {
            fragments = removeForReplacement(cursor);
        }
    } else {
        leaveObject(cursor);  // never in the block of a line or a break
    }
    QTextCharFormat format = insertionFormat(cursor);
    if (replacing) {
        setAnnotations(format, fragments);
    }
    setCrossReference(format, reference);
    cursor.insertText(QString(QChar::ObjectReplacementCharacter), format);
    const CursorPosition after = absoluteToCursorPosition(document, cursor.position());
    document->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = after, .selection = {}}] { m_stepCursor = state; }));
    step.endEditBlock();
    m_learnableChange.reset();

    m_selectionAnchor = after;
    finishEdit(cursor);
    return true;
}

bool BookEditor::insertFigureList(const QString& title)
{
    if (refusesChange() || isInTable()) {
        return false;
    }
    ensureDocument();
    QTextDocument* document = m_textBuffer.get();
    QTextCursor cursor = createCursor(document, m_cursorPosition);
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }

    // The replaced selection, the heading and the list: one undo step. The paragraph after
    // the list is in the style Enter would start there.
    cursor.beginEditBlock();
    removeKeepingAnnotations(cursor);
    QTextBlockFormat nextFormat = paragraphBlockFormat();
    setParagraphStyle(nextFormat,
                      m_paragraphStyles.nextStyleOf(paragraphStyleOf(cursor.blockFormat())));
    // A heading of the list, unless a heading stands right before it
    if (const QString heading = captionTextOf(title);
        !heading.isEmpty() && !followsHeading(cursor)) {
        insertListHeading(cursor, heading, nextFormat);
    }
    insertObject(cursor, TextObject::FigureList, nextFormat);
    cursor.endEditBlock();
    finishEdit(cursor);
    return true;
}

bool BookEditor::goToCaption(const QString& id)
{
    if (!m_textBuffer) {
        return false;
    }
    const std::vector<BookCaption>& own = captionNumbers().own();
    const auto caption = std::ranges::find_if(own, [&id](const BookCaption& each) {
        return each.id == id && each.position >= 0;
    });
    if (caption == own.end()) {
        return false;
    }
    const QTextBlock block = m_textBuffer->findBlock(caption->position);
    if (const std::optional<int> image = firstImageOf(*m_textBuffer, imageBlockOfCaption(block))) {
        selectImage(*image);
    } else {
        clearSelection();
        const CursorPosition place =
            absoluteToCursorPosition(m_textBuffer.get(), caption->position);
        m_selectionAnchor = place;
        setCursorPosition(place);
    }
    ensureCursorVisible();
    update();
    return true;
}

std::optional<BookEditor::CaptionLink> BookEditor::captionLinkAt(const QPointF& widgetPos) const
{
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr || !m_renderPipeline) {
        return std::nullopt;
    }
    const CaptionNumbers& numbers = layout->captionNumbers();
    const QPointF docPoint = documentPointAt(widgetPos);

    // A cross-reference that is a link: the character under the point
    const int hit = layout->hitTest(docPoint, Qt::ExactHit);
    if (hit >= 0) {
        const QTextFormat format = captionNumberCharFormat(hit);
        if (const std::optional<CrossReference> reference = crossReferenceOf(format);
            reference && reference->link) {
            if (const BookCaption* caption = numbers.find(reference->target)) {
                return CaptionLink{.captionId = caption->id, .elementId = caption->elementId};
            }
            return std::nullopt;  // a caption the book does not have
        }
    }

    // A row of a list of figures
    const int number = layout->blockNumberAt(docPoint);
    const QTextBlock block = m_textBuffer->findBlockByNumber(number);
    if (!block.isValid() || blockObject(block) != TextObject::FigureList) {
        return std::nullopt;
    }
    const QPointF inBlock(docPoint.x(), docPoint.y() - layout->blockY(number));
    if (const std::optional<FigureListRow> row = layout->figureListRowAt(block.position(), inBlock)) {
        return CaptionLink{.captionId = row->id, .elementId = row->elementId};
    }
    return std::nullopt;
}

void BookEditor::followCaptionLink(const CaptionLink& link)
{
    if (link.elementId.isEmpty()) {
        goToCaption(link.captionId);
    } else {
        emit captionOpenAsked(link.elementId, link.captionId);
    }
}

// =============================================================================
// Pasted numbers
// =============================================================================

void BookEditor::renewPastedCaptionIds(int from, int to)
{
    if (!m_textBuffer || from >= to) {
        return;
    }
    // The ids the text had outside the pasted part, and those of the book around it: a copy of
    // a caption gets a number of its own (a caption cut and pasted keeps its id: it is gone)
    QTextDocument* document = m_textBuffer.get();
    QSet<QString> taken = contextCaptionIds(m_captionContext);
    PastedNumbers pasted;
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        addCaptionNumbers(block, from, to, pasted, taken);
    }
    QTextCursor cursor(document);
    bool joined = false;
    for (auto& [position, number] : pasted) {
        if (!number.id.isEmpty() && !taken.contains(number.id)) {
            taken.insert(number.id);
            continue;
        }
        number.id = newCaptionId(taken);
        taken.insert(number.id);
        if (!joined) {
            cursor.joinPreviousEditBlock();  // the paste's undo step
            joined = true;
        }
        cursor.setPosition(position);
        cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
        QTextCharFormat format = cursor.charFormat();
        setCaptionNumber(format, number);
        cursor.setCharFormat(format);
    }
    if (joined) {
        cursor.endEditBlock();
    }
}

}  // namespace kalahari::editor
