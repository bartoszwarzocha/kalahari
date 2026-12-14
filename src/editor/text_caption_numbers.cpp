// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_caption_numbers.cpp
/// @brief The numbers of the captions through the book, the texts of the fields and the list
///        of figures

#include "kalahari/editor/text_captions.h"

#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/text_fields.h"
#include "kalahari/editor/text_footnotes.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/editor/text_tables.h"

#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextDocument>
#include <QTextFragment>

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The words of a cross-reference that shows where its caption is
QString aboveText()
{
    //: A cross-reference to a caption earlier in the book. In Polish: powyżej
    return QCoreApplication::translate("CaptionNumbers", "above");
}

QString belowText()
{
    //: A cross-reference to a caption later in the book. In Polish: poniżej
    return QCoreApplication::translate("CaptionNumbers", "below");
}

/// The text a broken field shows
QString brokenText()
{
    return QStringLiteral("?");
}

/// The index of the first caption with each id
QHash<QString, int> indexById(const std::vector<BookCaption>& captions)
{
    QHash<QString, int> index;
    for (std::size_t i = 0; i < captions.size(); ++i) {
        if (!index.contains(captions[i].id)) {
            index.insert(captions[i].id, static_cast<int>(i));
        }
    }
    return index;
}

/// The count a label's counter starts from in a text: the one the context gives for it, none
/// for a label numbered per chapter, else the count of its captions in the texts before
int counterStart(const CaptionContext& context, const QString& label,
                 const QHash<QString, int>& countedBefore)
{
    if (const auto given = context.counted.constFind(label); given != context.counted.cend()) {
        return *given;
    }
    if (context.numberingOf(label).perChapter) {
        return 0;
    }
    return countedBefore.value(label);
}

/// A caption's own cross-reference as it shows: at most a label and a number, as a caption
/// shown in a caption might show itself again
/// The number of a caption with its label before it: "Figure 2"
QString labelAndNumber(const BookCaption& caption)
{
    return caption.label + QLatin1Char(' ') + caption.number;
}

}  // namespace

// =============================================================================
// The book around a text
// =============================================================================

CaptionNumbering CaptionContext::numberingOf(const QString& label) const
{
    return normalizedNumbering(numbering.value(label));
}

CaptionNumbers::CaptionNumbers(const QTextDocument& document, const CaptionContext& context)
    : m_before(context.before),
      m_after(context.after),
      m_beforeById(indexById(context.before)),
      m_afterById(indexById(context.after))
{
    // Through the whole book a label goes on from the numbers of the texts before
    QHash<QString, int> counted;
    for (const BookCaption& caption : m_before) {
        ++counted[caption.label];
    }
    QHash<QString, int> counters;
    for (const CaptionEntry& entry : captionEntries(document)) {
        auto counter = counters.find(entry.label);
        if (counter == counters.end()) {
            counter = counters.insert(entry.label, counterStart(context, entry.label, counted));
        }
        ++*counter;
        BookCaption caption;
        caption.id = entry.id;
        caption.label = entry.label;
        caption.number =
            captionNumberText(*counter, context.numberingOf(entry.label), context.chapter);
        caption.pieces = entry.pieces;
        caption.position = entry.position;
        m_ownAt.insert(entry.position, static_cast<int>(m_own.size()));
        if (!entry.id.isEmpty() && !m_ownById.contains(entry.id)) {
            m_ownById.insert(entry.id, static_cast<int>(m_own.size()));
        }
        m_own.push_back(std::move(caption));
    }
}

std::vector<BookCaption> CaptionNumbers::book() const
{
    std::vector<BookCaption> all;
    all.reserve(m_before.size() + m_own.size() + m_after.size());
    all.insert(all.end(), m_before.begin(), m_before.end());
    all.insert(all.end(), m_own.begin(), m_own.end());
    all.insert(all.end(), m_after.begin(), m_after.end());
    return all;
}

const BookCaption* CaptionNumbers::find(const QString& id) const
{
    if (id.isEmpty()) {
        return nullptr;
    }
    if (const auto own = m_ownById.constFind(id); own != m_ownById.cend()) {
        return &m_own[static_cast<size_t>(*own)];
    }
    if (const auto before = m_beforeById.constFind(id); before != m_beforeById.cend()) {
        return &m_before[static_cast<size_t>(*before)];
    }
    if (const auto after = m_afterById.constFind(id); after != m_afterById.cend()) {
        return &m_after[static_cast<size_t>(*after)];
    }
    return nullptr;
}

FieldText CaptionNumbers::fieldText(int position, const QTextFormat& format) const
{
    if (format.objectType() == CAPTION_NUMBER_OBJECT) {
        const auto own = m_ownAt.constFind(position);
        if (own == m_ownAt.cend()) {
            // Not counted yet (in the middle of a change)
            return {.text = brokenText(), .broken = false};
        }
        return {.text = m_own[static_cast<size_t>(*own)].number, .broken = false};
    }
    if (const std::optional<CrossReference> reference = crossReferenceOf(format)) {
        return referenceText(*reference, position);
    }
    if (const std::optional<TextField> field = textFieldOf(format)) {
        // Without the book and the view: the editor's layout gives the values it has
        return {.text = textFieldText(*field, FieldContext{}, FieldCounts{}), .broken = false};
    }
    return {};
}

FieldText CaptionNumbers::referenceText(const CrossReference& reference, int position) const
{
    const BookCaption* caption = find(reference.target);
    if (caption == nullptr) {
        return {.text = brokenText(), .broken = true};
    }
    switch (reference.shows) {
        case ReferenceShows::Number:
            break;
        case ReferenceShows::LabelAndNumber:
            return {.text = labelAndNumber(*caption), .broken = false};
        case ReferenceShows::Caption:
            return {.text = captionText(*caption), .broken = false};
        case ReferenceShows::Position: {
            bool above = false;
            if (caption->elementId.isEmpty() && caption->position >= 0 &&
                m_ownById.contains(caption->id)) {
                above = caption->position < position;
            } else {
                above = m_beforeById.contains(caption->id);
            }
            return {.text = above ? aboveText() : belowText(), .broken = false};
        }
    }
    return {.text = caption->number, .broken = false};
}

QString CaptionNumbers::captionText(const BookCaption& caption, int* numberStart,
                                    int* numberLength) const
{
    QString text;
    int start = -1;
    int length = 0;
    for (const CaptionPiece& piece : caption.pieces) {
        const bool ownNumber = piece.kind == CaptionPiece::Kind::Number &&
                               piece.text == caption.id && start < 0;
        if (ownNumber) {
            start = static_cast<int>(text.size());
            length = static_cast<int>(caption.number.size());
            text += caption.number;
        } else {
            text += pieceText(piece);
        }
    }
    if (numberStart != nullptr) {
        *numberStart = start;
    }
    if (numberLength != nullptr) {
        *numberLength = length;
    }
    return text;
}

QString CaptionNumbers::pieceText(const CaptionPiece& piece) const
{
    if (piece.kind == CaptionPiece::Kind::Text) {
        return piece.text;
    }
    const bool reference = piece.kind == CaptionPiece::Kind::Reference;
    const BookCaption* other = find(reference ? piece.reference.target : piece.text);
    if (other == nullptr) {
        return brokenText();
    }
    // A caption's own cross-references show at most a label and a number: a caption shown in
    // a caption might show itself again
    const bool withLabel = reference && piece.reference.shows != ReferenceShows::Number;
    return withLabel ? labelAndNumber(*other) : other->number;
}

std::vector<FigureListRow> CaptionNumbers::figureList() const
{
    std::vector<FigureListRow> rows;
    for (const BookCaption& caption : book()) {
        FigureListRow row;
        row.id = caption.id;
        row.elementId = caption.elementId;
        int start = -1;
        int length = 0;
        row.text = captionText(caption, &start, &length);
        row.numberStart = start;
        row.numberLength = start >= 0 ? length : 0;
        rows.push_back(std::move(row));
    }
    return rows;
}

void CaptionNumbers::shift(int from, int delta)
{
    if (delta == 0) {
        return;
    }
    m_ownAt.clear();
    for (size_t i = 0; i < m_own.size(); ++i) {
        BookCaption& caption = m_own[i];
        if (caption.position >= from) {
            caption.position += delta;
        }
        m_ownAt.insert(caption.position, static_cast<int>(i));
    }
}

std::vector<QString> fieldTexts(const QTextDocument& document, const CaptionNumbers& numbers,
                                int from, int to)
{
    return fieldTexts(
        document, numbers,
        [&numbers](int position, const QTextFormat& format) {
            return numbers.fieldText(position, format);
        },
        from, to);
}

namespace {

/// A character of a field or of a list of figures, at its position
struct FieldCharacter {
    int position = 0;
    QTextCharFormat format;
};

/// Whether a fragment ends after @p from
bool endsAfter(const QTextFragment& fragment, int from)
{
    return fragment.isValid() && fragment.position() + fragment.length() > from;
}

/// Whether a format is one of a field or of a list of figures
bool isFieldOrListFormat(const QTextCharFormat& format)
{
    return isFieldFormat(format) || textObjectOf(format) == TextObject::FigureList;
}

/// Add the characters of the objects of a fragment between @p from and @p to
void addObjectCharacters(const QTextFragment& fragment, int from, int to,
                         std::vector<FieldCharacter>& characters)
{
    const QString text = fragment.text();
    const QTextCharFormat format = fragment.charFormat();
    for (int i = 0; i < text.size(); ++i) {
        const int position = fragment.position() + i;
        if (position >= from && position < to && text.at(i) == QChar::ObjectReplacementCharacter) {
            characters.push_back({.position = position, .format = format});
        }
    }
}

/// The characters of the fields and the lists of figures between @p from and @p to, in their
/// order
std::vector<FieldCharacter> fieldCharacters(const QTextDocument& document, int from, int to)
{
    std::vector<FieldCharacter> characters;
    for (QTextBlock block = document.findBlock(from); block.isValid() && block.position() < to;
         block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!endsAfter(fragment, from)) {
                continue;
            }
            if (fragment.position() >= to) {
                break;
            }
            if (isFieldOrListFormat(fragment.charFormat())) {
                addObjectCharacters(fragment, from, to, characters);
            }
        }
    }
    return characters;
}

/// The text of the list of figures: its rows, one a line
QString figureListText(const CaptionNumbers& numbers)
{
    QStringList rows;
    for (const FigureListRow& row : numbers.figureList()) {
        rows << row.text;
    }
    return rows.join(QLatin1Char('\n'));
}

}  // namespace

std::vector<QString> fieldTexts(const QTextDocument& document, const CaptionNumbers& numbers,
                                const FieldTextOf& textOf, int from, int to)
{
    std::vector<QString> texts;
    std::optional<QString> list;  // made once, when a list is found
    for (const FieldCharacter& character : fieldCharacters(document, from, to)) {
        if (isFieldFormat(character.format)) {
            texts.push_back(textOf(character.position, character.format).text);
            continue;
        }
        if (!list) {
            list = figureListText(numbers);
        }
        texts.push_back(*list);
    }
    return texts;
}

}  // namespace kalahari::editor
