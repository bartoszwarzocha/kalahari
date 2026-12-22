// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_paragraphs.cpp
/// @brief Import of RTF: the paragraphs, their lists, the page breaks and the sections

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/detail/rtf_reader_internal.h"
#include "kalahari/editor/detail/word_units.h"
#include "kalahari/editor/paragraph_format.h"
#include "kalahari/editor/text_lists.h"

#include <QChar>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QRegularExpression>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor::rtf {

namespace {

constexpr char16_t SECTION_SIGN = 0x00A7;    ///< The square of the font Wingdings
constexpr char16_t PRIVATE_BULLET = 0xF0B7;  ///< The bullet of Symbol as Word writes it in \u
constexpr char16_t PRIVATE_SQUARE = 0xF0A7;  ///< The square of Wingdings as Word writes it in \u

/// The value of a Roman number ("iv": 4); 0: not one
int romanValue(const QString& text) {
    static const QHash<QChar, int> digits{
        {u'i', 1}, {u'v', 5}, {u'x', 10}, {u'l', 50}, {u'c', 100}, {u'd', 500}, {u'm', 1000},
    };
    int value = 0;
    int largest = 0;
    for (const QChar ch : std::views::reverse(text)) {
        const int digit = digits.value(ch.toLower(), 0);
        if (digit == 0) {
            return 0;
        }
        value += digit < largest ? -digit : digit;
        largest = std::max(largest, digit);
    }
    return value;
}

/// The bullet of the book's lists for a list item's mark; @p fallback when it is none of them
QString bulletOf(QChar mark, const QString& fallback) {
    switch (mark.unicode()) {
        case BULLET_DISC:
        case BULLET_CIRCLE:
        case BULLET_SQUARE:
        case BULLET_DASH:
        case BULLET_CHECK:
        case BULLET_ARROW:
            return {mark};
        case SYMBOL_BULLET:
        case PRIVATE_BULLET:
            return {QChar(BULLET_DISC)};
        case u'o':  // Courier New's "o": Word's bullet of the second level
            return {QChar(BULLET_CIRCLE)};
        case SECTION_SIGN:
        case PRIVATE_SQUARE:
            return {QChar(BULLET_SQUARE)};
        case u'-':
            return {QChar(BULLET_DASH)};
        default:
            return fallback;
    }
}

/// The format and the start of a numbered level of the number of its first item: "3", "iv",
/// "B"
void numberFrom(const QString& number, ListLevel& numbered) {
    const bool upper = number.at(0).isUpper();
    const int roman = romanValue(number);
    if (number.at(0).isDigit()) {
        numbered.format = ListNumberFormat::Decimal;
        numbered.start = std::clamp(number.toInt(), MIN_LIST_NUMBER, MAX_LIST_NUMBER);
    } else if (roman > 0 && (number.size() > 1 ||
                             number.compare(QLatin1String("i"), Qt::CaseInsensitive) == 0)) {
        numbered.format = upper ? ListNumberFormat::UpperRoman : ListNumberFormat::LowerRoman;
        numbered.start = std::min(roman, MAX_LIST_NUMBER);
    } else {
        numbered.format = upper ? ListNumberFormat::UpperAlpha : ListNumberFormat::LowerAlpha;
        numbered.start = number.size() == 1 ? number.at(0).toLower().unicode() - u'a' + 1 : 1;
    }
}

/// The format of a level of a list, of the mark of its first item ("1.", "a)", "iv.", "•")
ListLevel listLevelOf(const QString& text, int level) {
    static const QRegularExpression pattern(QStringLiteral("^\\(?([0-9]+|[A-Za-z]+)([.)])?\\)?$"));
    const QString mark = text.simplified().remove(QLatin1Char(' '));
    const QRegularExpressionMatch match = pattern.match(mark);
    const QString number = match.captured(1);
    // A letter alone is a bullet of a font ("o" of Courier New)
    if (!match.hasMatch() || (number.at(0).isLetter() && match.captured(2).isEmpty())) {
        ListLevel bullet = ListDefinition::defaultLevel(ListKind::Bulleted, level);
        bullet.bullet = bulletOf(mark.isEmpty() ? QChar() : mark.at(0), bullet.bullet);
        return bullet;
    }
    ListLevel numbered = ListDefinition::defaultLevel(ListKind::Numbered, level);
    if (!match.captured(2).isEmpty()) {
        numbered.suffix = match.captured(2);
    }
    numberFrom(number, numbered);
    return numbered;
}

/// The line spacing of \sl and \slmult
LineSpacing lineSpacingOf(int line, bool multiple) {
    if (multiple) {
        return {.rule = LineSpacingRule::Multiple, .value = std::abs(line) / SINGLE_LINE};
    }
    return {.rule = line > 0 ? LineSpacingRule::AtLeast : LineSpacingRule::Exactly,
            .value = std::abs(line) / TWIPS_PER_POINT};
}

}  // namespace

void RtfReader::endParagraph() {
    const State& now = state();
    if (now.destination != Destination::Body || now.hidden) {
        return;
    }
    ImportBlock block = finishParagraph(now.paragraph);
    if (m_sinks.size() == 1 && now.paragraph.inTable) {
        m_cell.blocks.push_back(std::move(block));
        return;
    }
    if (block.own.pageBreakBefore.value_or(false) && m_sinks.size() == 1) {
        block.own.pageBreakBefore.reset();
        pushPageBreak();  // the paragraph before it is finished
    }
    pushBlock(std::move(block));
}

ImportBlock RtfReader::finishParagraph(const ParagraphState& paragraph) {
    Sink& into = sink();
    ImportBlock block = std::exchange(into.paragraph, ImportBlock());
    block.style = styleOf(paragraph.style);
    block.headingLevel = paragraph.outline;
    block.align = paragraph.align;
    block.own = paragraph.own;
    if (paragraph.line && *paragraph.line != 0) {
        block.own.lineSpacing = lineSpacingOf(*paragraph.line, paragraph.lineMultiple);
    }
    if (paragraph.list > 0 || m_hasListText) {
        const int level = std::clamp(paragraph.listLevel, 0, LIST_LEVELS - 1);
        block.list = listOf(paragraph.list, level);
        block.listLevel = level;
        block.own.leftIndent.reset();  // the list's levels have them
        block.own.firstLineIndent.reset();
    }
    m_listText.clear();
    m_hasListText = false;
    if (into.target == Sink::Target::Body && !block.style.isEmpty()) {
        ++m_used[block.style];
    }
    return block;
}

int RtfReader::listOf(int key, int level) {
    auto it = m_lists.constFind(key);
    if (it == m_lists.cend()) {
        const ListLevel first = listLevelOf(m_listText, level);
        it = m_lists.insert(key, static_cast<int>(m_document.lists.size()));
        m_document.lists.push_back(
            ListDefinition::ofKind(first.isBullet() ? ListKind::Bulleted : ListKind::Numbered));
    }
    const int index = *it;
    const qint64 seen = (static_cast<qint64>(index) * LIST_LEVELS) + level;
    if (!m_listLevels.contains(seen)) {
        m_listLevels.insert(seen);
        m_document.lists[static_cast<size_t>(index)].levels.at(static_cast<size_t>(level)) =
            listLevelOf(m_listText, level);
    }
    return index;
}

void RtfReader::pushBlock(ImportBlock block) {
    Sink& into = sink();
    if (into.target != Sink::Target::Body) {
        into.blocks.push_back(std::move(block));
        return;
    }
    flushTable();
    m_sectionBreak = false;
    m_document.blocks.push_back(std::move(block));
}

void RtfReader::addPageBreak() {
    const State& now = state();
    if (now.destination != Destination::Body || now.hidden || m_sinks.size() > 1 ||
        now.paragraph.inTable) {
        return;
    }
    if (!sink().paragraph.runs.empty()) {
        endParagraph();
    }
    pushPageBreak();
}

void RtfReader::pushPageBreak() {
    flushTable();
    m_sectionBreak = false;
    if (!m_document.blocks.empty() &&
        m_document.blocks.back().kind == ImportBlock::Kind::PageBreak) {
        return;
    }
    ImportBlock page;
    page.kind = ImportBlock::Kind::PageBreak;
    m_document.blocks.push_back(std::move(page));
}

void RtfReader::endSection() {
    if (state().destination != Destination::Body || m_sinks.size() > 1) {
        return;
    }
    if (!sink().paragraph.runs.empty()) {
        endParagraph();
    }
    addPageBreak();
    m_sectionBreak = !m_document.blocks.empty() &&
                     m_document.blocks.back().kind == ImportBlock::Kind::PageBreak;
}

void RtfReader::continueSection() {
    if (m_sectionBreak && !m_document.blocks.empty() &&
        m_document.blocks.back().kind == ImportBlock::Kind::PageBreak) {
        m_document.blocks.pop_back();
    }
    m_sectionBreak = false;
}

}  // namespace kalahari::editor::rtf
