// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_formatting.cpp
/// @brief BookEditor: character formatting and fonts

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/core/logger.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/character_format.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_lists.h>

#include <QTextBoundaryFinder>

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief Call @p visit with the format and the place in the document of each fragment of
/// text of a range (objects aside), cut to the range
template <typename Visit>
void forEachTextFragment(const QTextDocument& document, const SelectionRange& range, Visit visit)
{
    for (int i = range.start.paragraph; i <= range.end.paragraph; ++i) {
        const QTextBlock block = document.findBlockByNumber(i);
        if (!block.isValid()) {
            continue;
        }
        const int start = i == range.start.paragraph ? range.start.offset : 0;
        const int end = i == range.end.paragraph ? range.end.offset : block.length() - 1;
        const int from = block.position() + start;
        const int to = block.position() + end;
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const int fragmentFrom = fragment.position();
            const int fragmentTo = fragmentFrom + fragment.length();
            const QTextCharFormat format = fragment.charFormat();
            if (fragmentTo <= from || fragmentFrom >= to ||
                textObjectOf(format) != TextObject::None) {
                continue;
            }
            visit(format, std::max(fragmentFrom, from), std::min(fragmentTo, to));
        }
    }
}

/// @brief Keep in @p shown the parts @p other has the same
void keepCommonParts(CharacterFormat& shown, const CharacterFormat& other)
{
    const auto common = [](auto& part, const auto& otherPart) {
        if (part != otherPart) {
            part.reset();
        }
    };
    common(shown.family, other.family);
    common(shown.size, other.size);
    common(shown.bold, other.bold);
    common(shown.italic, other.italic);
    common(shown.underline, other.underline);
    common(shown.strikethrough, other.strikethrough);
    common(shown.position, other.position);
    common(shown.capitals, other.capitals);
    common(shown.letterSpacing, other.letterSpacing);
    common(shown.color, other.color);
    common(shown.highlight, other.highlight);
}

/// @brief Whether all fragments of a block's text from @p start to @p end (offsets in the
///        block) have what @p has says
template <typename Has>
bool allFragmentsHave(const QTextBlock& block, int start, int end, Has has)
{
    const int from = block.position() + start;
    const int to = block.position() + end;
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const int fragmentFrom = fragment.position();
        const int fragmentTo = fragmentFrom + fragment.length();
        if (fragment.isValid() && fragmentTo > from && fragmentFrom < to &&
            !has(fragment.charFormat())) {
            return false;
        }
    }
    return true;
}

/// @brief Give the pending format the text color and the highlight that the wanted format has
///        and the place's has not. No brush: the automatic color, no highlight (the pending
///        format adds to the place's).
void addPendingColors(QTextCharFormat& pending, const QTextCharFormat& wanted,
                      const QTextCharFormat& place)
{
    if (const QColor color = textColorOf(wanted); color != textColorOf(place)) {
        pending.setForeground(color.isValid() ? QBrush(color) : QBrush());
    }
    if (const QColor color = highlightColorOf(wanted); color != highlightColorOf(place)) {
        pending.setBackground(color.isValid() ? QBrush(color) : QBrush());
    }
}

/// @brief A change of the case of the letters of a fragment of text, which keeps its format
struct CaseReplacement {
    int from;
    int to;
    QString text;
    QTextCharFormat format;
};

/// @brief The changes of the case of the letters of a range: fragment by fragment, so that
///        each keeps its format and annotations, and the paragraphs they change. The text
///        keeps its length (changedCase()), so the selection stays on it.
struct CaseChanges {
    std::vector<CaseReplacement> replacements;
    std::vector<int> paragraphs;
};

/// @brief Add the changes of the fragments of a paragraph's text from @p start to @p end
///        (offsets in the paragraph), its text with the case changed being @p changed
void addFragmentChanges(const QTextBlock& block, int start, int end, const QString& changed,
                        std::vector<CaseReplacement>& replacements)
{
    const QString text = block.text();
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const int from = std::max(fragment.position() - block.position(), start);
        const int to = std::min(fragment.position() - block.position() + fragment.length(), end);
        if (from >= to || textObjectOf(fragment.charFormat()) != TextObject::None) {
            continue;
        }
        if (QString part = changed.mid(from, to - from);
            part != QStringView(text).mid(from, to - from)) {
            replacements.push_back({.from = block.position() + from, .to = block.position() + to,
                                    .text = std::move(part), .format = fragment.charFormat()});
        }
    }
}

/// @brief The changes of the case of the letters of a range of a document (objects aside)
CaseChanges caseChangesOf(const QTextDocument& document, const SelectionRange& range,
                          CaseChange change)
{
    CaseChanges changes;
    for (int i = range.start.paragraph; i <= range.end.paragraph; ++i) {
        const QTextBlock block = document.findBlockByNumber(i);
        if (!block.isValid() || blockObject(block) != TextObject::None) {
            continue;
        }
        const int start = i == range.start.paragraph ? range.start.offset : 0;
        const int end = i == range.end.paragraph ? range.end.offset : block.length() - 1;
        const QString changed = changedCase(block.text(), start, end, change);
        if (changed == block.text()) {
            continue;
        }
        changes.paragraphs.push_back(i);
        addFragmentChanges(block, start, end, changed, changes.replacements);
    }
    return changes;
}

}  // namespace

// =============================================================================
// Formatting (Phase 7.2)
// =============================================================================

void BookEditor::toggleBold()
{
    toggleFormat(InlineFormat::Bold);
}

void BookEditor::toggleItalic()
{
    toggleFormat(InlineFormat::Italic);
}

void BookEditor::toggleUnderline()
{
    toggleFormat(InlineFormat::Underline);
}

void BookEditor::toggleStrikethrough()
{
    toggleFormat(InlineFormat::Strikethrough);
}

bool BookEditor::isBold() const
{
    return hasFormat(InlineFormat::Bold);
}

bool BookEditor::isItalic() const
{
    return hasFormat(InlineFormat::Italic);
}

bool BookEditor::isUnderline() const
{
    return hasFormat(InlineFormat::Underline);
}

bool BookEditor::isStrikethrough() const
{
    return hasFormat(InlineFormat::Strikethrough);
}

void BookEditor::toggleSuperscript()
{
    toggleFormat(InlineFormat::Superscript);
}

void BookEditor::toggleSubscript()
{
    toggleFormat(InlineFormat::Subscript);
}

void BookEditor::toggleSmallCaps()
{
    toggleFormat(InlineFormat::SmallCaps);
}

void BookEditor::toggleAllCaps()
{
    toggleFormat(InlineFormat::AllCaps);
}

bool BookEditor::isSuperscript() const
{
    return hasFormat(InlineFormat::Superscript);
}

bool BookEditor::isSubscript() const
{
    return hasFormat(InlineFormat::Subscript);
}

bool BookEditor::isSmallCaps() const
{
    return hasFormat(InlineFormat::SmallCaps);
}

bool BookEditor::isAllCaps() const
{
    return hasFormat(InlineFormat::AllCaps);
}

void BookEditor::toggleFormat(InlineFormat formatType)
{
    if (refusesChange()) {
        return;
    }
    core::Logger::getInstance().debug("BookEditor::toggleFormat() called - "
        "type={}, hasSelection={}, cursor=({}, {})",
        formatName(formatType), hasSelection(), m_cursorPosition.paragraph,
        m_cursorPosition.offset);

    if (!m_textBuffer) {
        return;
    }

    // Text: the selection, or the word with the cursor inside it. The format goes when all
    // of it has it, else all of it gets it.
    if (const std::optional<SelectionRange> range = formatRange()) {
        const bool on = !rangeHasFormat(*range, formatType);
        applyCharFormat(*range, withFormat(QTextCharFormat(), formatType, on));
        core::Logger::getInstance().debug("BookEditor::toggleFormat() - formatting {} {}",
            on ? "applied" : "removed", formatName(formatType));
        return;
    }

    // Elsewhere, the text typed next: it gets the format when it would be without it, and
    // the other way round. When the place gives it so, the format given goes: given twice,
    // the typed text is as without it.
    const bool on = !formatHas(typingFormat(), formatType);
    setPendingFormat(pendingFor(withFormat(typingFormat(), formatType, on)));
    core::Logger::getInstance().debug("BookEditor::toggleFormat() - text typed next: {} {}",
        formatName(formatType), on ? "on" : "off");
}

const char* BookEditor::formatName(InlineFormat formatType)
{
    switch (formatType) {
        case InlineFormat::Bold:
            return "bold";
        case InlineFormat::Italic:
            return "italic";
        case InlineFormat::Underline:
            return "underline";
        case InlineFormat::Strikethrough:
            return "strikethrough";
        case InlineFormat::Superscript:
            return "superscript";
        case InlineFormat::Subscript:
            return "subscript";
        case InlineFormat::SmallCaps:
            return "small caps";
        case InlineFormat::AllCaps:
            return "all caps";
    }
    return "";
}

QTextCharFormat BookEditor::withFormat(QTextCharFormat format, InlineFormat formatType,
                                       std::optional<bool> on)
{
    switch (formatType) {
        case InlineFormat::Bold:
            format.clearProperty(QTextFormat::FontWeight);
            break;
        case InlineFormat::Italic:
            format.clearProperty(QTextFormat::FontItalic);
            break;
        case InlineFormat::Underline:
            format.clearProperty(QTextFormat::FontUnderline);
            format.clearProperty(QTextFormat::TextUnderlineStyle);
            break;
        case InlineFormat::Strikethrough:
            format.clearProperty(QTextFormat::FontStrikeOut);
            break;
        case InlineFormat::Superscript:
        case InlineFormat::Subscript:
            format.clearProperty(QTextFormat::TextVerticalAlignment);
            break;
        case InlineFormat::SmallCaps:
        case InlineFormat::AllCaps:
            format.clearProperty(QTextFormat::FontCapitalization);
            break;
    }
    if (on) {
        turnFormat(format, formatType, *on);
    }
    return format;
}

void BookEditor::turnFormat(QTextCharFormat& format, InlineFormat formatType, bool on)
{
    switch (formatType) {
        case InlineFormat::Bold:
            format.setFontWeight(on ? QFont::Bold : QFont::Normal);
            break;
        case InlineFormat::Italic:
            format.setFontItalic(on);
            break;
        case InlineFormat::Underline:
            format.setFontUnderline(on);
            break;
        case InlineFormat::Strikethrough:
            format.setFontStrikeOut(on);
            break;
        case InlineFormat::Superscript:
            format.setVerticalAlignment(on ? QTextCharFormat::AlignSuperScript
                                           : QTextCharFormat::AlignNormal);
            break;
        case InlineFormat::Subscript:
            format.setVerticalAlignment(on ? QTextCharFormat::AlignSubScript
                                           : QTextCharFormat::AlignNormal);
            break;
        case InlineFormat::SmallCaps:
            format.setFontCapitalization(on ? QFont::SmallCaps : QFont::MixedCase);
            break;
        case InlineFormat::AllCaps:
            format.setFontCapitalization(on ? QFont::AllUppercase : QFont::MixedCase);
            break;
    }
}

bool BookEditor::hasFormat(InlineFormat formatType) const
{
    if (!m_textBuffer) {
        return false;
    }
    if (hasSelection()) {
        return rangeHasFormat(m_selection.normalized(), formatType);
    }
    return formatHas(typingFormat(), formatType);
}

bool BookEditor::formatHas(const QTextCharFormat& format, InlineFormat formatType)
{
    switch (formatType) {
        case InlineFormat::Bold:
            return format.fontWeight() >= QFont::Bold;
        case InlineFormat::Italic:
            return format.fontItalic();
        case InlineFormat::Underline:
            return format.fontUnderline();
        case InlineFormat::Strikethrough:
            return format.fontStrikeOut();
        case InlineFormat::Superscript:
            return format.verticalAlignment() == QTextCharFormat::AlignSuperScript;
        case InlineFormat::Subscript:
            return format.verticalAlignment() == QTextCharFormat::AlignSubScript;
        case InlineFormat::SmallCaps:
            return format.fontCapitalization() == QFont::SmallCaps;
        case InlineFormat::AllCaps:
            return format.fontCapitalization() == QFont::AllUppercase;
    }
    return false;
}

bool BookEditor::rangeHasFormat(const SelectionRange& range, InlineFormat formatType) const
{
    // The document's text FRAGMENTS (runs of uniform formatting), not one QTextCursor per
    // character: that was O(N) cursor allocations and made "select all + bold" take ~10 s on
    // a large chapter. Fragment iteration is O(runs), effectively instant.
    const auto has = [formatType](const QTextCharFormat& format) {
        return formatHas(format, formatType);
    };
    for (int i = range.start.paragraph; i <= range.end.paragraph; ++i) {
        const QTextBlock block = m_textBuffer->findBlockByNumber(i);
        const int start = (i == range.start.paragraph) ? range.start.offset : 0;
        const int end =
            std::max(0, (i == range.end.paragraph) ? range.end.offset : block.length() - 1);
        // A block with nothing selected has nothing to say
        if (block.isValid() && start < end && !allFragmentsHave(block, start, end, has)) {
            return false;
        }
    }
    return true;
}

std::optional<SelectionRange> BookEditor::formatRange() const
{
    if (hasSelection()) {
        return m_selection.normalized();
    }

    // The word the cursor is inside of, as in Word and LibreOffice: at its start or end the
    // format is for the text typed next
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    const QString text = block.isValid() ? block.text() : QString();
    const int offset = m_cursorPosition.offset;
    if (offset <= 0 || offset >= text.size()) {
        return std::nullopt;
    }
    QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
    finder.setPosition(offset);
    if (finder.isAtBoundary()) {
        return std::nullopt;
    }
    const qsizetype start = finder.toPreviousBoundary();
    finder.setPosition(offset);
    const qsizetype end = finder.toNextBoundary();

    // Letters or digits, with what joins them (an apostrophe); not spaces kept together
    const QStringView word = QStringView(text).mid(start, end - start);
    if (start < 0 || end < 0 ||
        std::none_of(word.begin(), word.end(), [](QChar ch) { return ch.isLetterOrNumber(); })) {
        return std::nullopt;
    }
    const int paragraph = m_cursorPosition.paragraph;
    return SelectionRange{.start = {.paragraph = paragraph, .offset = static_cast<int>(start)},
                          .end = {.paragraph = paragraph, .offset = static_cast<int>(end)}};
}

void BookEditor::applyCharFormat(const SelectionRange& range, const QTextCharFormat& format)
{
    // One undo step. Undoing or redoing it brings back the cursor and selection it was made
    // with: QTextDocument would put the cursor at the end of the text it changed, with no
    // selection.
    QTextCursor cursor = createCursor(m_textBuffer.get(), range.start, range.end);
    cursor.beginEditBlock();
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = m_cursorPosition, .selection = m_selection}] {
            m_stepCursor = state;
        }));
    cursor.mergeCharFormat(format);
    cursor.endEditBlock();

    emit contentChanged();
    update();
}

QTextCharFormat BookEditor::pendingFormat() const
{
    // The cursor may have left without the pipeline having been told yet
    if (hasSelection() || m_cursorPosition != m_pendingFormatAt) {
        return {};
    }
    return m_pendingFormat;
}

void BookEditor::setPendingFormat(const QTextCharFormat& format)
{
    m_pendingFormat = format;
    m_pendingFormatAt = m_cursorPosition;
}

QTextCharFormat BookEditor::placeFormat() const
{
    if (!m_textBuffer) {
        return {};
    }
    return insertionFormat(createCursor(m_textBuffer.get(), m_cursorPosition));
}

QTextCharFormat BookEditor::typingFormat() const
{
    QTextCharFormat format = placeFormat();
    format.merge(pendingFormat());
    return format;
}

QString BookEditor::fontFamilyOf(const QTextCharFormat& format) const
{
    const QStringList families = format.fontFamilies().toStringList();
    return families.isEmpty() ? m_appearance.typography.textFont.family() : families.first();
}

int BookEditor::fontSizeOf(const QTextCharFormat& format) const
{
    const int size = static_cast<int>(format.fontPointSize());
    return size > 0 ? size : m_appearance.typography.textFont.pointSize();
}

qreal BookEditor::fontPointSizeOf(const QTextCharFormat& format) const
{
    const qreal size = format.fontPointSize();
    return size > 0 ? size : m_appearance.typography.textFont.pointSizeF();
}

CharacterFormat BookEditor::characterFormatOf(const QTextCharFormat& format) const
{
    CharacterFormat shown;
    shown.family = fontFamilyOf(format);
    shown.size = fontPointSizeOf(format);
    shown.bold = formatHas(format, InlineFormat::Bold);
    shown.italic = formatHas(format, InlineFormat::Italic);
    shown.underline = formatHas(format, InlineFormat::Underline);
    shown.strikethrough = formatHas(format, InlineFormat::Strikethrough);
    shown.position = formatHas(format, InlineFormat::Superscript) ? QTextCharFormat::AlignSuperScript
                     : formatHas(format, InlineFormat::Subscript) ? QTextCharFormat::AlignSubScript
                                                                   : QTextCharFormat::AlignNormal;
    shown.capitals = formatHas(format, InlineFormat::SmallCaps) ? QFont::SmallCaps
                     : formatHas(format, InlineFormat::AllCaps) ? QFont::AllUppercase
                                                                 : QFont::MixedCase;
    shown.letterSpacing = format.doubleProperty(KmlPropLetterSpacing);
    shown.color = textColorOf(format);
    shown.highlight = highlightColorOf(format);
    return shown;
}

std::vector<BookEditor::FormatPiece> BookEditor::changedFormatPieces(
    const SelectionRange& range, const std::function<void(QTextCharFormat&)>& change) const
{
    std::vector<FormatPiece> pieces;
    forEachTextFragment(*m_textBuffer, range,
                        [&pieces, &change](const QTextCharFormat& format, int from, int to) {
                            QTextCharFormat changed = format;
                            change(changed);
                            if (changed != format) {
                                pieces.push_back({.from = from, .to = to, .format = changed});
                            }
                        });

    // An empty paragraph of a selection: the text typed there
    if (range.start.paragraph != range.end.paragraph) {
        for (QTextBlock block = m_textBuffer->findBlockByNumber(range.start.paragraph);
             block.isValid() && block.blockNumber() <= range.end.paragraph; block = block.next()) {
            if (block.length() == 1 && blockObject(block) == TextObject::None) {
                QTextCharFormat changed = block.charFormat();
                change(changed);
                if (changed != block.charFormat()) {
                    pieces.push_back({.from = block.position(),
                                      .to = block.position(),
                                      .format = changed,
                                      .emptyParagraph = true});
                }
            }
        }
    }
    return pieces;
}

void BookEditor::setFormats(const std::vector<FormatPiece>& pieces,
                            const std::vector<std::pair<QTextBlock, QTextBlockFormat>>& blocks)
{
    std::vector<std::pair<QTextBlock, QTextBlockFormat>> changed;
    std::copy_if(blocks.begin(), blocks.end(), std::back_inserter(changed),
                 [](const auto& entry) { return entry.first.blockFormat() != entry.second; });
    if (pieces.empty() && changed.empty()) {
        return;
    }

    QTextCursor cursor(m_textBuffer.get());
    cursor.beginEditBlock();
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = m_cursorPosition, .selection = m_selection}] {
            m_stepCursor = state;
        }));
    for (const FormatPiece& piece : pieces) {
        cursor.setPosition(piece.from);
        if (piece.emptyParagraph) {
            cursor.setBlockCharFormat(piece.format);
            continue;
        }
        cursor.setPosition(piece.to, QTextCursor::KeepAnchor);
        cursor.setCharFormat(piece.format);
    }
    for (const auto& [block, format] : changed) {
        cursor.setPosition(block.position());
        cursor.setBlockFormat(format);
    }
    cursor.endEditBlock();

    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }
    emit contentChanged();
    update();
}

void BookEditor::changeCharFormat(const std::function<void(QTextCharFormat&)>& change)
{
    if (refusesChange() || !m_textBuffer) {
        return;
    }
    if (const std::optional<SelectionRange> range = formatRange()) {
        setFormats(changedFormatPieces(*range, change));
        return;
    }
    QTextCharFormat wanted = typingFormat();
    change(wanted);
    setPendingFormat(pendingFor(wanted));
}

QTextCharFormat BookEditor::pendingFor(const QTextCharFormat& wanted) const
{
    const QTextCharFormat place = placeFormat();
    QTextCharFormat pending;
    if (fontFamilyOf(wanted) != fontFamilyOf(place)) {
        pending.setFontFamilies({fontFamilyOf(wanted)});
    }
    if (fontPointSizeOf(wanted) != fontPointSizeOf(place)) {
        pending.setFontPointSize(fontPointSizeOf(wanted));
    }
    if (formatHas(wanted, InlineFormat::Bold) != formatHas(place, InlineFormat::Bold)) {
        pending.setFontWeight(formatHas(wanted, InlineFormat::Bold) ? QFont::Bold : QFont::Normal);
    }
    if (wanted.fontItalic() != place.fontItalic()) {
        pending.setFontItalic(wanted.fontItalic());
    }
    if (wanted.fontUnderline() != place.fontUnderline()) {
        pending.setFontUnderline(wanted.fontUnderline());
    }
    if (wanted.fontStrikeOut() != place.fontStrikeOut()) {
        pending.setFontStrikeOut(wanted.fontStrikeOut());
    }
    if (wanted.verticalAlignment() != place.verticalAlignment()) {
        pending.setVerticalAlignment(wanted.verticalAlignment());
    }
    if (wanted.fontCapitalization() != place.fontCapitalization()) {
        pending.setFontCapitalization(wanted.fontCapitalization());
    }
    if (wanted.doubleProperty(KmlPropLetterSpacing) != place.doubleProperty(KmlPropLetterSpacing)) {
        pending.setProperty(KmlPropLetterSpacing, wanted.doubleProperty(KmlPropLetterSpacing));
    }
    addPendingColors(pending, wanted, place);
    return pending;
}

// =============================================================================
// More of the character formatting
// =============================================================================

CharacterFormat BookEditor::shownCharacterFormat() const
{
    if (!m_textBuffer || !hasSelection()) {
        return characterFormatOf(typingFormat());
    }
    std::optional<CharacterFormat> shown;
    forEachTextFragment(*m_textBuffer, m_selection.normalized(),
                        [this, &shown](const QTextCharFormat& format, int, int) {
                            const CharacterFormat part = characterFormatOf(format);
                            if (!shown) {
                                shown = part;
                            } else {
                                keepCommonParts(*shown, part);
                            }
                        });
    // A selection of objects or empty paragraphs only: as the text typed there
    return shown ? *shown : characterFormatOf(typingFormat());
}

void BookEditor::applyCharacterFormat(const CharacterFormat& changes)
{
    changeCharFormat([&changes](QTextCharFormat& format) { mergeCharacterFormat(format, changes); });
}

void BookEditor::changeCase(CaseChange change)
{
    if (refusesChange() || !m_textBuffer) {
        return;
    }
    const std::optional<SelectionRange> range = formatRange();
    if (!range) {
        return;
    }
    const CaseChanges changes = caseChangesOf(*m_textBuffer, *range, change);
    if (changes.replacements.empty()) {
        return;
    }

    // One undo step that brings back the cursor and selection it was made with
    QTextCursor cursor(m_textBuffer.get());
    cursor.beginEditBlock();
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = m_cursorPosition, .selection = m_selection}] {
            m_stepCursor = state;
        }));
    for (const CaseReplacement& replacement : changes.replacements) {
        cursor.setPosition(replacement.from);
        cursor.setPosition(replacement.to, QTextCursor::KeepAnchor);
        cursor.insertText(replacement.text, replacement.format);
    }
    cursor.endEditBlock();
    m_learnableChange.reset();

    update();
    emit contentChanged();
    for (const int paragraph : changes.paragraphs) {
        emit paragraphModified(paragraph);
    }
}

// =============================================================================
// Font of the selection, the word with the cursor or the text typed next
// =============================================================================

void BookEditor::setSelectionFontFamily(const QString& family)
{
    if (refusesChange()) {
        return;
    }
    if (!m_textBuffer) {
        return;
    }

    QTextCharFormat format;
    format.setFontFamilies({family});
    if (const std::optional<SelectionRange> range = formatRange()) {
        applyCharFormat(*range, format);
        return;
    }

    // The text typed next. The editor's own font stays: the settings dialog owns it
    // (editor.fontFamily), and saving the settings would bring it back.
    QTextCharFormat pending = pendingFormat();
    if (family == fontFamilyOf(placeFormat())) {
        pending.clearProperty(QTextFormat::FontFamilies);
    } else {
        pending.setFontFamilies({family});
    }
    setPendingFormat(pending);
}

void BookEditor::setSelectionFontSize(int pointSize)
{
    if (refusesChange()) {
        return;
    }
    if (!m_textBuffer) {
        return;
    }

    QTextCharFormat format;
    format.setFontPointSize(pointSize);
    if (const std::optional<SelectionRange> range = formatRange()) {
        applyCharFormat(*range, format);
        return;
    }

    // The text typed next; the editor's own size stays (editor.fontSize, see above)
    QTextCharFormat pending = pendingFormat();
    if (pointSize == fontSizeOf(placeFormat())) {
        pending.clearProperty(QTextFormat::FontPointSize);
    } else {
        pending.setFontPointSize(pointSize);
    }
    setPendingFormat(pending);
}

QString BookEditor::currentFontFamily() const
{
    return fontFamilyOf(typingFormat());
}

int BookEditor::currentFontSize() const
{
    return fontSizeOf(typingFormat());
}

}  // namespace kalahari::editor
