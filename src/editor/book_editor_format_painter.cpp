// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_format_painter.cpp
/// @brief BookEditor: Clear Formatting, Copy Formatting and Paste Formatting

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_lists.h>

#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief The character properties Clear Formatting takes off text: the inline formats, the
/// font, the colors, the capitals and the letter spacing (KML <b>, <i>, <u>, <s>, <sub>, <sup>
/// and the attributes of <span>); Copy Formatting remembers them
constexpr std::array<int, 14> CLEARED_CHARACTER_PROPERTIES{
    QTextFormat::FontWeight,        QTextFormat::FontItalic,
    QTextFormat::FontUnderline,     QTextFormat::TextUnderlineStyle,
    QTextFormat::FontStrikeOut,     QTextFormat::TextVerticalAlignment,
    QTextFormat::FontFamilies,      QTextFormat::FontFamily,
    QTextFormat::FontPointSize,     QTextFormat::FontPixelSize,
    QTextFormat::ForegroundBrush,   QTextFormat::BackgroundBrush,
    QTextFormat::FontCapitalization, KmlPropLetterSpacing,
};

/// @brief @p format without the formatting Clear Formatting takes off; the annotations and
/// the references of the text stay
QTextCharFormat withoutClearedFormatting(QTextCharFormat format)
{
    for (const int property : CLEARED_CHARACTER_PROPERTIES) {
        format.clearProperty(property);
    }
    return format;
}

/// @brief Only the formatting of @p format Clear Formatting takes off
QTextCharFormat onlyClearedFormatting(const QTextCharFormat& format)
{
    QTextCharFormat only;
    for (const int property : CLEARED_CHARACTER_PROPERTIES) {
        if (format.hasProperty(property)) {
            only.setProperty(property, format.property(property));
        }
    }
    return only;
}

/// @brief What Copy Formatting remembers, for all the editors
struct CopiedFormatting {
    QTextCharFormat character;  ///< Only the formatting Clear Formatting takes off
    QString style;              ///< Empty when copied at an object
    ParagraphFormat paragraph;
    Qt::Alignment alignment;    ///< Its own; none: of the style
};

std::optional<CopiedFormatting>& copiedFormatting()
{
    static std::optional<CopiedFormatting> copied;
    return copied;
}

/// @brief Whether a selection @p range holds the whole paragraph @p block
bool holdsWholeParagraph(const SelectionRange& range, const QTextBlock& block)
{
    const int number = block.blockNumber();
    const bool fromItsStart = number > range.start.paragraph || range.start.offset == 0;
    const bool toItsEnd = number < range.end.paragraph || range.end.offset >= block.length() - 1;
    return fromItsStart && toItsEnd;
}

/// @brief A paragraph's block format @p format with the copied style, own formatting and
///        alignment; a list item keeps the indents of its level
QTextBlockFormat withCopiedParagraph(QTextBlockFormat format, const CopiedFormatting& copied)
{
    if (paragraphStyleOf(format) != copied.style) {
        setParagraphStyle(format, copied.style);
    }
    ParagraphFormat paragraph = copied.paragraph;
    if (isListItem(format)) {
        const ParagraphFormat own = paragraphFormatOf(format);
        paragraph.leftIndent = own.leftIndent;
        paragraph.firstLineIndent = own.firstLineIndent;
    }
    setParagraphFormat(format, paragraph);
    if (copied.alignment.toInt() != 0) {
        format.setAlignment(copied.alignment);
    } else {
        format.clearProperty(QTextFormat::BlockAlignment);
    }
    return format;
}

/// @brief The paragraphs of @p blocks a selection @p range holds whole, with the paragraph
///        formatting of @p copied
std::vector<std::pair<QTextBlock, QTextBlockFormat>> pastedParagraphs(
    const std::vector<QTextBlock>& blocks, const SelectionRange& range,
    const CopiedFormatting& copied)
{
    std::vector<std::pair<QTextBlock, QTextBlockFormat>> pasted;
    for (const QTextBlock& block : blocks) {
        if (holdsWholeParagraph(range, block)) {
            pasted.emplace_back(block, withCopiedParagraph(block.blockFormat(), copied));
        }
    }
    return pasted;
}

/// @brief The paragraphs whose new formats of @p formats put them in other styles
std::vector<QTextBlock> restyledParagraphs(
    const std::vector<std::pair<QTextBlock, QTextBlockFormat>>& formats)
{
    std::vector<QTextBlock> restyled;
    for (const auto& [block, format] : formats) {
        if (paragraphStyleOf(format) != paragraphStyleOf(block.blockFormat())) {
            restyled.push_back(block);
        }
    }
    return restyled;
}

}  // namespace

void BookEditor::clearFormatting()
{
    if (refusesChange() || !m_textBuffer) {
        return;
    }

    // The paragraphs of the selection, or the one at the cursor, lose their own alignments
    // and formatting (indents, spacing, line spacing, breaks); their styles and lists stay
    std::vector<std::pair<QTextBlock, QTextBlockFormat>> blocks;
    for (const QTextBlock& block : selectedTextBlocks()) {
        QTextBlockFormat format = block.blockFormat();
        format.clearProperty(QTextFormat::BlockAlignment);
        clearParagraphFormat(format);
        blocks.emplace_back(block, format);
    }

    // The selection or the word loses the formatting given by hand, objects aside: one undo
    // step with the paragraphs
    const std::optional<SelectionRange> range = formatRange();
    std::vector<FormatPiece> pieces;
    if (range) {
        pieces = changedFormatPieces(
            *range, [](QTextCharFormat& format) { format = withoutClearedFormatting(format); });
    }
    setFormats(pieces, blocks);

    // Without a selection or a word: the text typed next is without the inline formats, the
    // capitals and the letter spacing, whatever the text before it has. Its font and colors
    // stay those of the place: given here, the editor's own font would be saved with the text
    // as a font of its own.
    if (!range) {
        setPendingFormat(formattingTurnedOff(placeFormat()));
    }
}

QTextCharFormat BookEditor::formattingTurnedOff(const QTextCharFormat& place)
{
    // The pending format adds to the place's, so what the place has is turned off
    QTextCharFormat pending;
    if (formatHas(place, InlineFormat::Bold)) {
        pending.setFontWeight(QFont::Normal);
    }
    if (formatHas(place, InlineFormat::Italic)) {
        pending.setFontItalic(false);
    }
    if (formatHas(place, InlineFormat::Underline)) {
        pending.setFontUnderline(false);
    }
    if (formatHas(place, InlineFormat::Strikethrough)) {
        pending.setFontStrikeOut(false);
    }
    if (place.verticalAlignment() != QTextCharFormat::AlignNormal) {
        pending.setVerticalAlignment(QTextCharFormat::AlignNormal);
    }
    if (place.fontCapitalization() != QFont::MixedCase) {
        pending.setFontCapitalization(QFont::MixedCase);
    }
    if (place.doubleProperty(KmlPropLetterSpacing) != 0.0) {
        pending.setProperty(KmlPropLetterSpacing, 0.0);
    }
    return pending;
}

void BookEditor::copyFormatting()
{
    if (!m_textBuffer) {
        return;
    }
    // The first character of the selection, or the text typed at the cursor
    QTextCharFormat format = typingFormat();
    int paragraph = m_cursorPosition.paragraph;
    if (hasSelection()) {
        const SelectionRange range = m_selection.normalized();
        QTextCursor cursor = createCursor(m_textBuffer.get(), range.start);
        cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
        format = cursor.charFormat();
        paragraph = range.start.paragraph;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(paragraph);
    CopiedFormatting copied;
    copied.character = onlyClearedFormatting(format);
    if (block.isValid() && blockObject(block) == TextObject::None) {
        copied.style = paragraphStyleOf(block.blockFormat());
        copied.paragraph = paragraphFormatOf(block.blockFormat());
        copied.alignment = ownAlignment(block.blockFormat());
    }
    copiedFormatting() = copied;
}

bool BookEditor::hasCopiedFormatting()
{
    return copiedFormatting().has_value();
}

void BookEditor::pasteFormatting()
{
    const std::optional<CopiedFormatting> held = copiedFormatting();
    if (refusesChange() || !m_textBuffer || !held) {
        return;
    }
    const CopiedFormatting& copied = *held;
    const auto change = [&copied](QTextCharFormat& format) {
        format = withoutClearedFormatting(format);
        format.merge(copied.character);
    };

    // The paragraphs the selection holds whole get the style, own formatting and alignment
    std::vector<std::pair<QTextBlock, QTextBlockFormat>> blocks;
    if (hasSelection() && !copied.style.isEmpty()) {
        blocks = pastedParagraphs(selectedTextBlocks(), m_selection.normalized(), copied);
    }
    const std::vector<QTextBlock> restyled = restyledParagraphs(blocks);

    if (const std::optional<SelectionRange> range = formatRange()) {
        setFormats(changedFormatPieces(*range, change), blocks);
    } else {
        QTextCharFormat wanted = typingFormat();
        change(wanted);
        setPendingFormat(pendingFor(wanted));
    }
    if (!restyled.empty()) {
        checkParagraphsAgain(restyled);  // Code is not checked, the other styles are
    }
}

}  // namespace kalahari::editor
