// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_accessible.cpp
/// @brief Accessibility interface implementation for BookEditor (OpenSpec #00042 Task 7.16)
/// Phase 11: Migrated to QTextDocument-based architecture

#include <kalahari/editor/book_editor_accessible.h>

#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/text_keys.h>

#include <QAbstractTextDocumentLayout>
#include <QKeySequence>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>
#include <QWidget>

#include <algorithm>

namespace kalahari::editor {

namespace {

/// The length of @p text as an offset of Qt's accessibility interface, which counts in int
int offsetLength(const QString& text) {
    return static_cast<int>(text.length());
}

/// The key that moves the cursor where the action goes, as the system writes it
QString keyText(TextKeyAction action) {
    for (const TextKey& textKey : textKeys(isMacOS())) {
        if (textKey.action == action && !textKey.extendSelection) {
            return QKeySequence(textKey.keys).toString(QKeySequence::NativeText);
        }
    }
    return {};
}

}  // namespace

BookEditorAccessible::BookEditorAccessible(BookEditor* editor)
    : QAccessibleWidget(editor, QAccessible::EditableText, tr("Book Editor"))
{
}

QAccessible::Role BookEditorAccessible::role() const
{
    return QAccessible::EditableText;
}

QAccessible::State BookEditorAccessible::state() const
{
    QAccessible::State s = QAccessibleWidget::state();

    BookEditor* editor = bookEditor();
    if (editor != nullptr) {
        // Mark as editable
        s.editable = true;

        // Multi-line editor
        s.multiLine = true;

        // Selection state
        s.selectable = true;
        if (editor->hasSelection()) {
            s.selected = true;
        }

        // Focus state
        if (editor->hasFocus()) {
            s.focused = true;
        }

        // A chapter of a book open read-only
        s.readOnly = editor->isReadOnly();
    }

    return s;
}

QString BookEditorAccessible::text(QAccessible::Text t) const
{
    BookEditor* editor = bookEditor();
    if (editor == nullptr) {
        return {};
    }

    switch (t) {
    case QAccessible::Name:
        return tr("Book Editor");

    case QAccessible::Description:
        return tr("Text editor for writing and editing book content");

    case QAccessible::Value:
        // Return current line text for screen readers (Phase 11: QTextDocument), with its
        // line breaks as line ends, as in the text of the whole document (toPlainText())
        if (auto* doc = editor->textDocument()) {
            const auto& pos = editor->cursorPosition();
            const QTextBlock block = doc->findBlockByNumber(pos.paragraph);
            if (block.isValid()) {
                return block.text().replace(QChar(QChar::LineSeparator), QLatin1Char('\n'));
            }
        }
        return {};

    case QAccessible::Help:
        // The keys of the editor on the system the program runs on
        return tr("The arrow keys move the cursor; %1 and %2 go to the start and the end of the "
                  "text")
            .arg(keyText(TextKeyAction::DocumentStart), keyText(TextKeyAction::DocumentEnd));

    default:
        return QAccessibleWidget::text(t);
    }
}

void* BookEditorAccessible::interface_cast(QAccessible::InterfaceType t)
{
    if (t == QAccessible::TextInterface) {
        return static_cast<QAccessibleTextInterface*>(this);
    }
    return QAccessibleWidget::interface_cast(t);
}

int BookEditorAccessible::selectionCount() const
{
    BookEditor* editor = bookEditor();
    if (editor != nullptr && editor->hasSelection()) {
        return 1;
    }
    return 0;
}

void BookEditorAccessible::addSelection(int startOffset, int endOffset)
{
    BookEditor* editor = bookEditor();
    if (editor == nullptr || editor->textDocument() == nullptr) {
        return;
    }

    int startPara = 0, startChar = 0;
    int endPara = 0, endChar = 0;

    fromAbsoluteOffset(startOffset, startPara, startChar);
    fromAbsoluteOffset(endOffset, endPara, endChar);

    SelectionRange selection;
    selection.start = CursorPosition{.paragraph = startPara, .offset = startChar};
    selection.end = CursorPosition{.paragraph = endPara, .offset = endChar};

    editor->setSelection(selection);
}

void BookEditorAccessible::removeSelection(int /*selectionIndex*/)
{
    BookEditor* editor = bookEditor();
    if (editor != nullptr) {
        editor->clearSelection();
    }
}

void BookEditorAccessible::setSelection(int /*selectionIndex*/, int startOffset, int endOffset)
{
    addSelection(startOffset, endOffset);
}

int BookEditorAccessible::cursorPosition() const
{
    BookEditor* editor = bookEditor();
    if (editor == nullptr) {
        return 0;
    }

    const auto& pos = editor->cursorPosition();
    return toAbsoluteOffset(pos.paragraph, pos.offset);
}

void BookEditorAccessible::setCursorPosition(int position)
{
    BookEditor* editor = bookEditor();
    if (editor == nullptr) {
        return;
    }

    int paraIndex = 0, charOffset = 0;
    fromAbsoluteOffset(position, paraIndex, charOffset);

    editor->setCursorPosition(CursorPosition{.paragraph = paraIndex, .offset = charOffset});
}

QString BookEditorAccessible::text(int startOffset, int endOffset) const
{
    const QString fullText = documentText();
    const int from = std::max(startOffset, 0);
    const int to = std::min(endOffset, offsetLength(fullText));
    if (from >= to) {
        return {};
    }

    return fullText.mid(from, to - from);
}

int BookEditorAccessible::characterCount() const
{
    return offsetLength(documentText());
}

QRect BookEditorAccessible::characterRect(int offset) const
{
    BookEditor* editor = bookEditor();
    auto* doc = editor != nullptr ? editor->textDocument() : nullptr;
    if (doc == nullptr) {
        return {};
    }

    int paraIndex = 0, charOffset = 0;
    fromAbsoluteOffset(offset, paraIndex, charOffset);

    // Get block and layout (Phase 11: QTextDocument)
    const QTextBlock block = doc->findBlockByNumber(paraIndex);
    if (!block.isValid()) {
        return {};
    }

    QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (layout == nullptr) {
        return {};
    }

    // Get cursor rect from QTextLayout
    const QTextLine line = layout->lineForTextPosition(charOffset);
    if (!line.isValid()) {
        return {};
    }

    const qreal x = line.cursorToX(charOffset);
    const QRectF cursorRect(x, line.y(), 2.0, line.height());

    // Convert to screen coordinates
    const QPoint widgetPos = editor->mapToGlobal(QPoint(0, 0));
    const qreal scrollOffset = editor->scrollOffset();
    const qreal paraY = doc->documentLayout()->blockBoundingRect(block).y();

    QRect screenRect;
    screenRect.setX(widgetPos.x() + static_cast<int>(cursorRect.x()));
    screenRect.setY(widgetPos.y() + static_cast<int>(paraY - scrollOffset + cursorRect.y()));
    screenRect.setWidth(std::max(1, static_cast<int>(cursorRect.width())));
    screenRect.setHeight(static_cast<int>(cursorRect.height()));

    return screenRect;
}

int BookEditorAccessible::offsetAtPoint(const QPoint& point) const
{
    BookEditor* editor = bookEditor();
    if (editor == nullptr) {
        return -1;
    }

    // Convert from screen to widget coordinates
    // Note: widgetPos would be used for proper hit testing in future implementation
    (void)editor->mapFromGlobal(point);

    // Use BookEditor's hit testing
    // This is simplified - would need proper positionFromPoint integration
    // For now, return cursor position
    return cursorPosition();
}

void BookEditorAccessible::scrollToSubstring(int startOffset, int /*endOffset*/)
{
    BookEditor* editor = bookEditor();
    if (editor == nullptr) {
        return;
    }

    int paraIndex = 0, charOffset = 0;
    fromAbsoluteOffset(startOffset, paraIndex, charOffset);

    // Move cursor to position and ensure visible (Phase 11)
    editor->setCursorPosition(CursorPosition{.paragraph = paraIndex, .offset = charOffset});
    editor->ensureCursorVisible();
    editor->update();
}

void BookEditorAccessible::selection(int selectionIndex, int* startOffset, int* endOffset) const
{
    if (selectionIndex != 0 || startOffset == nullptr || endOffset == nullptr) {
        if (startOffset != nullptr) {
            *startOffset = 0;
        }
        if (endOffset != nullptr) {
            *endOffset = 0;
        }
        return;
    }

    BookEditor* editor = bookEditor();
    if (editor == nullptr || !editor->hasSelection()) {
        *startOffset = 0;
        *endOffset = 0;
        return;
    }

    const SelectionRange sel = editor->selection();
    *startOffset = toAbsoluteOffset(sel.start.paragraph, sel.start.offset);
    *endOffset = toAbsoluteOffset(sel.end.paragraph, sel.end.offset);
}

QString BookEditorAccessible::attributes(int offset, int* startOffset, int* endOffset) const
{
    BookEditor* editor = bookEditor();
    auto* doc = editor != nullptr ? editor->textDocument() : nullptr;
    if (doc == nullptr) {
        if (startOffset != nullptr) {
            *startOffset = offset;
        }
        if (endOffset != nullptr) {
            *endOffset = offset;
        }
        return {};
    }

    int paraIndex = 0, charOffset = 0;
    fromAbsoluteOffset(offset, paraIndex, charOffset);

    // Get block for style info (Phase 11: QTextDocument)
    const QTextBlock block = doc->findBlockByNumber(paraIndex);
    if (!block.isValid()) {
        if (startOffset != nullptr) {
            *startOffset = offset;
        }
        if (endOffset != nullptr) {
            *endOffset = offset;
        }
        return {};
    }

    // Calculate run boundaries (for now, whole paragraph)
    const int paraStart = toAbsoluteOffset(paraIndex, 0);
    const int paraEnd = toAbsoluteOffset(paraIndex, offsetLength(block.text()));

    if (startOffset != nullptr) {
        *startOffset = paraStart;
    }
    if (endOffset != nullptr) {
        *endOffset = paraEnd;
    }

    // Return basic style attributes from QTextBlockFormat
    // Format: "key1:value1;key2:value2"
    QString attrs;

    const QTextBlockFormat format = block.blockFormat();
    // Could add alignment, indent, etc. from format
    // For now, return minimal attributes
    return attrs;
}

BookEditor* BookEditorAccessible::bookEditor() const
{
    return qobject_cast<BookEditor*>(widget());
}

int BookEditorAccessible::toAbsoluteOffset(int paragraphIndex, int charOffset) const
{
    BookEditor* editor = bookEditor();
    auto* doc = editor != nullptr ? editor->textDocument() : nullptr;
    if (doc == nullptr) {
        return 0;
    }

    int offset = 0;

    // Phase 11: iterate QTextBlocks
    for (int i = 0; i < paragraphIndex && i < doc->blockCount(); ++i) {
        const QTextBlock block = doc->findBlockByNumber(i);
        if (block.isValid()) {
            offset += offsetLength(block.text());
            offset += 1;  // Newline between paragraphs
        }
    }

    return offset + charOffset;
}

void BookEditorAccessible::fromAbsoluteOffset(int absoluteOffset, int& paragraphIndex, int& charOffset) const
{
    BookEditor* editor = bookEditor();
    auto* doc = editor != nullptr ? editor->textDocument() : nullptr;
    if (doc == nullptr) {
        paragraphIndex = 0;
        charOffset = 0;
        return;
    }

    int remaining = absoluteOffset;

    // Phase 11: iterate QTextBlocks
    for (int i = 0; i < doc->blockCount(); ++i) {
        const QTextBlock block = doc->findBlockByNumber(i);
        if (!block.isValid()) {
            continue;
        }

        const int blockLen = offsetLength(block.text());
        if (remaining <= blockLen) {
            paragraphIndex = i;
            charOffset = remaining;
            return;
        }

        remaining -= blockLen;
        remaining -= 1;  // Newline

        if (remaining < 0) {
            // In the newline itself, go to end of this paragraph
            paragraphIndex = i;
            charOffset = blockLen;
            return;
        }
    }

    // Past end of document
    paragraphIndex = doc->blockCount() - 1;
    if (paragraphIndex < 0) {
        paragraphIndex = 0;
    }

    if (doc->blockCount() > 0) {
        const QTextBlock lastBlock = doc->findBlockByNumber(paragraphIndex);
        charOffset = lastBlock.isValid() ? offsetLength(lastBlock.text()) : 0;
    } else {
        charOffset = 0;
    }
}

QString BookEditorAccessible::documentText() const
{
    BookEditor* editor = bookEditor();
    const QTextDocument* doc = editor != nullptr ? editor->textDocument() : nullptr;
    if (doc == nullptr) {
        return {};
    }

    // Every edit raises revision(), so the text is read again only after a change
    if (doc != m_cachedDocument || doc->revision() != m_cachedRevision) {
        m_cachedText = doc->toPlainText();
        m_cachedDocument = doc;
        m_cachedRevision = doc->revision();
    }
    return m_cachedText;
}

// =========================================================================
// Factory Registration
// =========================================================================

namespace {

/// The accessibility interface of a BookEditor, for Qt's factory of interfaces
QAccessibleInterface* bookEditorAccessibleFactory(const QString& classname, QObject* object)
{
    if (classname == QLatin1String("kalahari::editor::BookEditor") && object != nullptr &&
        object->isWidgetType()) {
        auto* editor = qobject_cast<BookEditor*>(object);
        if (editor != nullptr) {
            return new BookEditorAccessible(editor);
        }
    }
    return nullptr;
}

}  // namespace

void installBookEditorAccessibility()
{
    QAccessible::installFactory(bookEditorAccessibleFactory);
}

}  // namespace kalahari::editor
