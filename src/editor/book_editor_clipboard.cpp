// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_clipboard.cpp
/// @brief BookEditor: the clipboard - copy, cut, paste, Paste Special and its forms, and text
///        dropped on the editor

#include "kalahari/editor/detail/pasted_content.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/kml_serializer.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/shared_history.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QClipboard>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMimeData>
#include <QUrl>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor {

using pasting::insertMimeData;
using pasting::pastedPlainText;

void BookEditor::copy() const
{
    if (std::unique_ptr<QMimeData> mimeData = createMimeDataFromSelection()) {
        QGuiApplication::clipboard()->setMimeData(mimeData.release());  // clipboard takes ownership
    }
}

void BookEditor::cut()
{
    if (refusesChange()) {
        return;
    }
    if (!hasSelection() || !m_textBuffer) {
        return;
    }

    // Copy first
    copy();

    // Then delete selection (one undo step), the writer's own deleting. The annotations go
    // to the clipboard with the text: pasted, they come back.
    const HandWriting writing(*this);
    removeSelection(false);
}

void BookEditor::paste()
{
    insertFromMimeData(QGuiApplication::clipboard()->mimeData());
}

void BookEditor::pasteAs(PasteMode mode)
{
    const QMimeData* clipboard = QGuiApplication::clipboard()->mimeData();
    if (mode != PasteMode::Text || clipboard == nullptr ||
        !clipboard->hasFormat(QString::fromLatin1(MIME_KML))) {
        insertMimeDataAs(clipboard, mode);
        return;
    }
    // Kalahari's own text without its formatting: its plain text, with the HTML that tells
    // its line breaks from its paragraph ends
    QMimeData plain;
    plain.setText(clipboard->text());
    if (clipboard->hasHtml()) {
        plain.setHtml(clipboard->html());
    }
    insertMimeDataAs(&plain, mode);
}

namespace {

/// Whether the data holds a picture: an image or picture files
bool hasPicture(const QMimeData& source)
{
    return source.hasImage() || !ClipboardHandler::pictureFilesOf(source).isEmpty();
}

/// Add the forms of the text of the data: with its formatting, merged with the text's, plain
void addTextForms(const QMimeData& source, std::vector<PasteForm>& forms)
{
    if (!source.hasText() || pastedPlainText(source.text()).isEmpty()) {
        return;
    }
    if (source.hasHtml()) {
        forms.push_back(PasteForm::Source);
        forms.push_back(PasteForm::Merge);
    }
    forms.push_back(PasteForm::Text);
}

/// Copy Kalahari's own text of the data, with the folder of its images
void copyKalahariForm(const QMimeData& source, QMimeData& alone)
{
    for (const char* format : {MIME_KML, MIME_IMAGES_FOLDER}) {
        const QString name = QString::fromLatin1(format);
        if (source.hasFormat(name)) {
            alone.setData(name, source.data(name));
        }
    }
}

/// Copy the text of the data; its HTML also tells the line breaks of the plain text from its
/// paragraph ends
void copyTextForm(const QMimeData& source, QMimeData& alone)
{
    alone.setText(source.text());
    if (source.hasHtml()) {
        alone.setHtml(source.html());
    }
}

/// Copy the picture of the data: its image, or its picture files
void copyPictureForm(const QMimeData& source, QMimeData& alone)
{
    if (source.hasImage()) {
        alone.setImageData(source.imageData());
        return;
    }
    QList<QUrl> files;
    for (const QString& file : ClipboardHandler::pictureFilesOf(source)) {
        files << QUrl::fromLocalFile(file);
    }
    alone.setUrls(files);
}

/// Copy only the form @p form of the data, which the paste reads as it reads it alone
void copyForm(const QMimeData& source, PasteForm form, QMimeData& alone)
{
    switch (form) {
        case PasteForm::Kalahari:
            copyKalahariForm(source, alone);
            return;
        case PasteForm::Source:
        case PasteForm::Merge:
        case PasteForm::Text:
            copyTextForm(source, alone);
            return;
        case PasteForm::Image:
            copyPictureForm(source, alone);
            return;
    }
}

/// How the paste reads a form of the data: the text as the form says, Kalahari's text and the
/// pictures as the writer pastes (@p usual)
PasteMode pasteModeOf(PasteForm form, PasteMode usual)
{
    switch (form) {
        case PasteForm::Source:
            return PasteMode::Source;
        case PasteForm::Merge:
            return PasteMode::Merge;
        case PasteForm::Text:
            return PasteMode::Text;
        case PasteForm::Kalahari:
        case PasteForm::Image:
            break;
    }
    return usual;
}

/// @brief The places of the text the KML of a copy holds, in its order (from, to)
using TextRanges = std::vector<std::pair<int, int>>;

/// @brief The element @p index of @p values, or @p fallback past their end
template <typename T>
T valueAt(const std::vector<T>& values, std::size_t index, const T& fallback)
{
    return index < values.size() ? values[index] : fallback;
}

/// @brief Add the list items of @p ranges of a document with the marks and the numbers the
///        editor shows: a part of a list goes on from the number of its first item
void addListMarks(const QTextDocument& document, const TextRanges& ranges, ListMarks& marks)
{
    const std::vector<QString> shownMarks = listMarkers(document);
    const std::vector<int> shownNumbers = listNumbers(document);
    for (const auto& [rangeFrom, rangeTo] : ranges) {
        const QTextBlock lastBlock = document.findBlock(rangeTo);
        for (QTextBlock block = document.findBlock(rangeFrom); block.isValid();
             block = block.next()) {
            if (blockObject(block) == TextObject::None && isListItem(block.blockFormat())) {
                const auto index = static_cast<std::size_t>(block.blockNumber());
                marks.marks.push_back(valueAt(shownMarks, index, QString()));
                marks.numbers.push_back(valueAt(shownNumbers, index, -1));
            }
            if (block == lastBlock) {
                break;
            }
        }
    }
}

/// @brief Add the numbers the editor shows of the notes in @p ranges
void addNoteNumbers(const FootnoteNumbers& notes, const TextRanges& ranges, ListMarks& marks)
{
    for (const auto& [rangeFrom, rangeTo] : ranges) {
        for (std::size_t i = 0; i < notes.notes().size(); ++i) {
            const int position = notes.notes()[i].position;
            if (position >= rangeFrom && position < rangeTo) {
                marks.notes.push_back(notes.number(i));
            }
        }
    }
}

/// @brief Add the picture of image @p image of a document (a copy of it alone), for the
///        programs that paste pictures
void addPicture(QMimeData& mime, const ImageStore& store, const QTextDocument& document,
                int image)
{
    const std::optional<ImageProperties> properties = imageAt(document, image);
    if (!properties.has_value()) {
        return;
    }
    if (const std::optional<QSize> pixels = store.pixelSize(properties->source)) {
        const QImage picture = store.picture(properties->source, *pixels);
        if (!picture.isNull()) {
            mime.setImageData(picture);
        }
    }
}

/// @brief Whether dropped data are pictures: picture files from a folder, or a picture from
///        a browser, its text empty
bool isPictureDrop(const QMimeData& source)
{
    return !source.hasFormat(QString::fromLatin1(MIME_KML)) &&
           (!ClipboardHandler::pictureFilesOf(source).isEmpty() ||
            (source.hasImage() && pastedPlainText(source.text()).trimmed().isEmpty()));
}

/// @brief Remove text moved by a drop from its place, in the drop's undo step: moved cells
///        leave their text, the cells staying
/// @param cells The cells moved; none: the text from @p from to @p to
/// @return A cursor at the place it left
QTextCursor removeMovedText(QTextDocument& document, const std::optional<TableCellRange>& cells,
                            int from, int to)
{
    QTextCursor oldPlace(&document);
    if (cells.has_value()) {
        const std::vector<QTextTableCell> cleared = startingCellsOf(*cells);
        for (const QTextTableCell& cell : std::views::reverse(cleared)) {
            clearCell(oldPlace, cell);
        }
    } else {
        removeKeepingTables(oldPlace, from, to, false);
    }
    return oldPlace;
}

}  // namespace

std::vector<PasteForm> BookEditor::pasteFormsOf(const QMimeData* source) const
{
    std::vector<PasteForm> forms;
    if (source == nullptr || m_readOnly) {
        return forms;
    }
    if (source->hasFormat(QString::fromLatin1(MIME_KML))) {
        forms.push_back(PasteForm::Kalahari);
    }
    addTextForms(*source, forms);
    if (m_imageStore->hasFolder() && hasPicture(*source)) {
        forms.push_back(PasteForm::Image);
    }
    return forms;
}

void BookEditor::insertInForm(const QMimeData* source, PasteForm form)
{
    const std::vector<PasteForm> forms = pasteFormsOf(source);
    if (std::ranges::find(forms, form) == forms.end()) {
        return;
    }
    // Only that form of the data, which the paste reads as it reads it alone
    QMimeData alone;
    copyForm(*source, form, alone);
    insertMimeDataAs(&alone, pasteModeOf(form, m_pasteMode));
}

void BookEditor::pasteInForm(PasteForm form)
{
    insertInForm(QGuiApplication::clipboard()->mimeData(), form);
}

std::unique_ptr<QMimeData> BookEditor::createMimeDataFromSelection() const
{
    if (!hasSelection() || !m_textBuffer) {
        return nullptr;
    }

    // The selection as it is: Qt's cursor would take a whole table the selection goes into.
    // Selected cells are a table of them.
    const SelectionRange sel = m_selection.normalized();
    const int from = calculateAbsolutePosition(sel.start);
    const int to = calculateAbsolutePosition(sel.end);
    const std::optional<TableCellRange> cells = selectedCellRange();
    const QString kml = cells ? KmlSerializer().toKml(*cells)
                              : KmlSerializer().toKml(m_textBuffer.get(), from, to);
    TextRanges ranges;  // what the KML holds, in its order
    if (cells) {
        for (const QTextTableCell& cell : startingCellsOf(*cells)) {
            ranges.emplace_back(cell.firstPosition(), cell.lastPosition());
        }
    } else {
        ranges.emplace_back(from, to);
    }

    ListMarks marks;
    addListMarks(*m_textBuffer, ranges, marks);
    // The numbers, references and fields as the editor shows them, with the whole book
    // counted
    const CaptionNumbers& numbers = captionNumbers();
    const FieldTextOf shownField = [this, &numbers](int position, const QTextFormat& format) {
        const auto* layout =
            qobject_cast<const KalahariTextDocumentLayout*>(m_textBuffer->documentLayout());
        return layout != nullptr ? layout->fieldText(position, format)
                                 : numbers.fieldText(position, format);
    };
    for (const auto& [rangeFrom, rangeTo] : ranges) {
        std::vector<QString> texts =
            fieldTexts(*m_textBuffer, numbers, shownField, rangeFrom, rangeTo);
        marks.fields.insert(marks.fields.end(), std::make_move_iterator(texts.begin()),
                            std::make_move_iterator(texts.end()));
    }
    // The notes with the numbers the editor shows
    if (const auto* layout =
            qobject_cast<const KalahariTextDocumentLayout*>(m_textBuffer->documentLayout())) {
        addNoteNumbers(layout->footnoteNumbers(), ranges, marks);
    }
    std::unique_ptr<QMimeData> mime = ClipboardHandler::mimeDataOf(kml, &marks, m_imageStore->folder());

    // An image alone also as a picture, for the programs that paste pictures
    if (const std::optional<int> image = selectedImage()) {
        addPicture(*mime, *m_imageStore, *m_textBuffer, *image);
    }
    return mime;
}

bool BookEditor::canInsertFromMimeData(const QMimeData* source) const
{
    if (source == nullptr) {
        return false;
    }
    if (source->hasFormat(QString::fromLatin1(MIME_KML)) || source->hasText()) {
        return true;
    }
    return m_imageStore->hasFolder() &&
           (source->hasImage() || !ClipboardHandler::pictureFilesOf(*source).isEmpty());
}

bool BookEditor::insertPicturesOf(const QMimeData& source)
{
    if (source.hasFormat(QString::fromLatin1(MIME_KML))) {
        return false;
    }
    // Files of pictures, one after the other; one of them stays selected
    const QStringList files = ClipboardHandler::pictureFilesOf(source);
    if (!files.isEmpty()) {
        int inserted = 0;
        for (const QString& file : files) {
            if (inserted > 0) {
                const CursorPosition after = m_cursorPosition;
                clearSelection();
                m_selectionAnchor = after;
                setCursorPosition(after);
            }
            inserted += insertImageFile(file) ? 1 : 0;
        }
        return true;
    }
    // A picture without text (a screenshot, a picture copied in a browser)
    if (source.hasImage() && pastedPlainText(source.text()).trimmed().isEmpty()) {
        insertPicture(qvariant_cast<QImage>(source.imageData()));
        return true;
    }
    return false;
}

void BookEditor::adoptPastedImages(const QMimeData& source, int from, const QTextCursor& cursor)
{
    const QString other =
        QString::fromUtf8(source.data(QString::fromLatin1(MIME_IMAGES_FOLDER)));
    if (other.isEmpty() || !m_imageStore->hasFolder() || !m_textBuffer ||
        !source.hasFormat(QString::fromLatin1(MIME_KML))) {
        return;
    }
    QHash<QString, QString> adopted;  // each file copied once
    QTextCursor edit(m_textBuffer.get());
    bool joined = false;
    for (const int position : imagePositions(*m_textBuffer, from, cursor.position())) {
        std::optional<ImageProperties> image = editor::imageAt(*m_textBuffer, position);
        if (!image) {
            continue;
        }
        auto known = adopted.constFind(image->source);
        if (known == adopted.cend()) {
            known = adopted.insert(image->source, m_imageStore->adoptSource(other, image->source));
        }
        if (*known == image->source) {
            continue;
        }
        if (!joined) {
            edit.joinPreviousEditBlock();  // the paste's undo step
            joined = true;
        }
        image->source = *known;
        edit.setPosition(position);
        edit.setPosition(position + 1, QTextCursor::KeepAnchor);
        QTextCharFormat format = edit.charFormat();
        setImage(format, *image);
        edit.setCharFormat(format);
    }
    if (joined) {
        edit.endEditBlock();
    }
}

void BookEditor::insertFromMimeData(const QMimeData* source)
{
    insertMimeDataAs(source, m_pasteMode);
}

void BookEditor::insertMimeDataAs(const QMimeData* source, PasteMode mode)
{
    if (refusesChange()) {
        return;
    }
    if (!canInsertFromMimeData(source)) {
        return;
    }
    // Pictures: inserted as images, where the text has a folder of images
    if (insertPicturesOf(*source)) {
        return;
    }
    // Text from other programs is cleaned first: nothing to insert, nothing replaced
    if (!source->hasFormat(QString::fromLatin1(MIME_KML)) &&
        pastedPlainText(source->text()).isEmpty()) {
        return;
    }
    ensureDocument();

    emit pastingStarted();
    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    const QTextCharFormat pending = pendingFormat();
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }
    const int from = cursor.selectionStart();
    insertMimeData(cursor, *source, mode, pending);
    adoptPastedImages(*source, from, cursor);
    renewPastedCaptionIds(from, cursor.position());
    renewPastedNoteIds(from, cursor.position());
    finishEdit(cursor);
    finishPasting();
}

void BookEditor::finishPasting()
{
    m_pasteLevels.insert(m_undoLevel);
    emit pastingFinished(m_undoLevel, false);
}

void BookEditor::setPasteMode(PasteMode mode)
{
    m_pasteMode = mode;
}

bool BookEditor::dropMimeData(const QMimeData* source, const CursorPosition& position,
                              bool moveSelection)
{
    if (refusesChange()) {
        return false;
    }
    if (!canInsertFromMimeData(source)) {
        return false;
    }
    ensureDocument();
    if (moveSelection && (!hasSelection() || isInSelection(position))) {
        return false;
    }

    // Files of pictures dropped from a folder, a picture dropped from a browser: images at
    // the drop point
    if (!moveSelection && isPictureDrop(*source)) {
        if (!m_imageStore->hasFolder()) {
            return false;
        }
        const CursorPosition at = validateCursorPosition(position);
        clearSelection();
        m_selectionAnchor = at;
        setCursorPosition(at);
        return insertPicturesOf(*source);
    }

    const SelectionRange moved = m_selection.normalized();
    const std::optional<TableCellRange> movedCells =
        moveSelection ? selectedCellRange() : std::nullopt;
    clearSelection();
    emit pastingStarted();

    // One undo step: moved text leaves its place, with its annotations, and lands at the
    // drop point. Both cursors stay at the same text while the other one edits the document.
    QTextCursor cursor = createCursor(m_textBuffer.get(), validateCursorPosition(position));
    QTextCursor oldPlace;
    cursor.beginEditBlock();
    if (moveSelection) {
        oldPlace = removeMovedText(*m_textBuffer, movedCells,
                                   calculateAbsolutePosition(moved.start),
                                   calculateAbsolutePosition(moved.end));
    }
    const int insertionStart = cursor.position();
    insertMimeData(cursor, *source, m_pasteMode);
    cursor.endEditBlock();
    adoptPastedImages(*source, insertionStart, cursor);
    renewPastedCaptionIds(insertionStart, cursor.position());
    renewPastedNoteIds(insertionStart, cursor.position());

    // The dropped text is selected, with the cursor at its end
    finishEdit(cursor);
    finishPasting();
    if (!oldPlace.isNull() && oldPlace.blockNumber() != m_cursorPosition.paragraph) {
        emit paragraphModified(oldPlace.blockNumber());
    }
    const QTextBlock startBlock = m_textBuffer->findBlock(insertionStart);
    m_selectionAnchor = {.paragraph = startBlock.blockNumber(),
                         .offset = insertionStart - startBlock.position()};
    setSelection({.start = m_selectionAnchor, .end = m_cursorPosition});
    return true;
}

bool BookEditor::canPaste() const
{
    return !m_readOnly && ClipboardHandler::canPaste();
}

}  // namespace kalahari::editor
