// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file formatting_marks.cpp
/// @brief Implementation of the formatting marks of a paragraph

#include "kalahari/editor/formatting_marks.h"

#include "kalahari/editor/kalahari_text_document_layout.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/text_tables.h"
#include "kalahari/gui/utils/scaled_font.h"

#include <QFontMetricsF>
#include <QString>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFormat>
#include <QTextLayout>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace kalahari::editor {

using gui::utils::scaledFont;

namespace {

/// A narrow no-break space: a no-break space too (°)
constexpr char16_t NARROW_NO_BREAK_SPACE = u' ';

/// Half of a width: a mark in the middle of a place starts half its width before it
constexpr qreal HALF = 0.5;

/// The mark of a character; 0 for a character without one
char16_t markOf(char16_t character) {
    switch (character) {
        case QChar::Space: return SPACE_MARK;
        case QChar::Nbsp:
        case NARROW_NO_BREAK_SPACE: return NO_BREAK_SPACE_MARK;
        case QChar::Tabulation: return TAB_MARK;
        case QChar::LineSeparator: return LINE_BREAK_MARK;
        case QChar::SoftHyphen: return OPTIONAL_HYPHEN_MARK;
        default: return 0;
    }
}

/// The font of a character format over the document's font, every property of it set: a
/// painter takes what a font leaves unset from its widget's font
QFont shownFont(const QTextCharFormat& format, const QFont& documentFont) {
    QFont font = format.font().resolve(documentFont);
    font.setResolveMask(QFont::AllPropertiesResolved);
    return font;
}

/// The font of a fragment as its line shows it: the document's font under the fragment's
/// format, with the format of the paragraph's style the layout puts over it
QFont fragmentFont(const QTextFragment& fragment, int offset, const QTextLayout& layout,
                   const QFont& documentFont) {
    QTextCharFormat format = fragment.charFormat();
    for (const QTextLayout::FormatRange& range : layout.formats()) {
        if (range.start <= offset && offset < range.start + range.length) {
            format.merge(range.format);
            break;
        }
    }
    return shownFont(format, documentFont);
}

/// The font of an empty paragraph: that of its style
QFont emptyParagraphFont(const QTextBlock& block, const QFont& documentFont) {
    QTextCharFormat format = block.charFormat();
    if (const auto* layout = qobject_cast<const KalahariTextDocumentLayout*>(
            block.document()->documentLayout())) {
        format.merge(layout->blockMetrics(block).charFormat);
    }
    return shownFont(format, documentFont);
}

/// The ¶ after a scene break, as it looks; none after the other objects (as wide as the text)
void addObjectMarks(const QTextBlock& block, const QTextLayout& layout, TextObject object,
                    std::vector<FormattingMark>& marks) {
    if (object != TextObject::SceneBreak) {
        return;
    }
    const QFont font = shownFont(QTextCharFormat(), block.document()->defaultFont());
    const auto* documentLayout =
        qobject_cast<const KalahariTextDocumentLayout*>(block.document()->documentLayout());
    const SceneBreakLook look =
        documentLayout != nullptr ? documentLayout->sceneBreakLook() : SceneBreakLook::Asterisks;

    // The layout draws the look in the middle of the object's box (drawInlineObject())
    const QTextLine line = layout.lineAt(0);
    const qreal left = line.cursorToX(0);
    const qreal width = line.cursorToX(1) - left;
    qreal shown = 0.0;
    if (const QString text = sceneBreakText(look); !text.isEmpty()) {
        shown = QFontMetricsF(font).horizontalAdvance(text);
    } else if (look == SceneBreakLook::Line) {
        shown = std::round(width * SCENE_BREAK_LINE_SHARE);
    }
    marks.push_back({.glyph = QChar(PARAGRAPH_MARK),
                     .position = QPointF(left + (width + shown) / 2.0, line.y() + line.ascent()),
                     .font = font});
}

/// Where the letters of a line stand
qreal baselineOf(const QTextLine& line) {
    return line.y() + line.ascent();
}

/// The mark of a soft hyphen: at the end of a line the hyphen is there, the mark after it;
/// inside a line it has no room, small, above the letters' middle
FormattingMark softHyphenMark(const QTextLayout& layout, const QTextLine& line, int position,
                              QChar glyph, const QFont& font, const QFontMetricsF& metrics) {
    const qreal x = line.cursorToX(position);
    const qreal baseline = baselineOf(line);
    const bool endsLine = position == line.textStart() + line.textLength() - 1 &&
                          line.lineNumber() + 1 < layout.lineCount();
    if (endsLine) {
        return {.glyph = glyph,
                .position = QPointF(x + metrics.horizontalAdvance(QLatin1Char('-')), baseline),
                .font = font};
    }
    const QFont small = scaledFont(font, INLINE_HYPHEN_MARK_SCALE);
    const qreal glyphWidth = QFontMetricsF(small).horizontalAdvance(glyph);
    return {.glyph = glyph,
            .position = QPointF(x - (glyphWidth * HALF), baseline - metrics.xHeight()),
            .font = small};
}

/// The mark of a space or a tab: in the middle of the space; a tab narrower than its arrow
/// from its start, after the word before it
FormattingMark spaceMark(const QTextLine& line, int position, bool tab, QChar glyph,
                         const QFont& font, const QFontMetricsF& metrics) {
    const qreal x1 = line.cursorToX(position);
    const qreal x2 = line.cursorToX(position + 1);
    const qreal glyphWidth = metrics.horizontalAdvance(glyph);
    qreal x = std::midpoint(x1, x2) - (glyphWidth * HALF);
    if (tab) {
        x = std::max(x, std::min(x1, x2));
    }
    return {.glyph = glyph, .position = QPointF(x, baselineOf(line)), .font = font};
}

/// The marks of the characters of a fragment of a paragraph, in its font
void addFragmentMarks(std::vector<FormattingMark>& marks, const QTextLayout& layout,
                      const QString& text, int start, const QFont& font) {
    const QFontMetricsF metrics(font);
    for (int index = 0; index < text.size(); ++index) {
        const char16_t character = text.at(index).unicode();
        const QChar glyph(markOf(character));
        if (glyph.isNull()) {
            continue;
        }
        const int position = start + index;
        const QTextLine line = layout.lineForTextPosition(position);
        if (!line.isValid()) {
            continue;
        }
        if (character == QChar::LineSeparator) {
            marks.push_back({.glyph = glyph,
                             .position = QPointF(line.cursorToX(position), baselineOf(line)),
                             .font = font});
        } else if (character == QChar::SoftHyphen) {
            marks.push_back(softHyphenMark(layout, line, position, glyph, font, metrics));
        } else {
            marks.push_back(
                spaceMark(line, position, character == QChar::Tabulation, glyph, font, metrics));
        }
    }
}

/// ¶ after the last character of a paragraph, in its font (an empty paragraph: in its style's
/// font); ¤ after the last paragraph of a cell
FormattingMark paragraphEndMark(const QTextBlock& block, const QTextLayout& layout,
                                const QFont& font) {
    const QTextLine last = layout.lineAt(layout.lineCount() - 1);
    const QTextTable* table = tableOf(block);
    const bool cellEnd = (table != nullptr) && table->cellAt(block.position()).lastPosition() ==
                                      block.position() + block.length() - 1;
    return {.glyph = QChar(cellEnd ? CELL_MARK : PARAGRAPH_MARK),
            .position = QPointF(last.cursorToX(block.length() - 1), baselineOf(last)), .font = font};
}

}  // namespace

std::vector<FormattingMark> formattingMarksOf(const QTextBlock& block) {
    std::vector<FormattingMark> marks;
    const QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (layout == nullptr || layout->lineCount() == 0) {
        return marks;
    }
    if (const TextObject object = blockObject(block); object != TextObject::None) {
        addObjectMarks(block, *layout, object, marks);
        return marks;
    }
    const QFont documentFont = block.document()->defaultFont();
    QFont lastFont = emptyParagraphFont(block, documentFont);
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        const int start = fragment.position() - block.position();
        lastFont = fragmentFont(fragment, start, *layout, documentFont);
        addFragmentMarks(marks, *layout, fragment.text(), start, lastFont);
    }
    marks.push_back(paragraphEndMark(block, *layout, lastFont));
    return marks;
}

}  // namespace kalahari::editor
