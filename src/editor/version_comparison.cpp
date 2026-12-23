// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file version_comparison.cpp
/// @brief A version of a text compared with the text as it is now, as a text to read

#include <kalahari/editor/version_comparison.h>

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/core/text_diff.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/kml_serializer.h>
#include <kalahari/editor/tab_guides.h>

#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>

#include <algorithm>

namespace kalahari::editor {

namespace {

using core::DiffPiece;
using core::DiffParagraph;

/// @brief The texts of the paragraphs of @p document
QStringList paragraphsOf(const QTextDocument& document) {
    QStringList paragraphs;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        paragraphs << block.text();
    }
    return paragraphs;
}

/// @brief @p format without annotations, with @p mark over it
QTextCharFormat shownFormat(QTextCharFormat format, const QTextCharFormat& mark) {
    setAnnotations(format, {});
    format.merge(mark);
    return format;
}

/// @brief Insert @p text at the cursor: the characters of @p block from @p offset with their
/// formats, @p mark over them; the text without formats when the block does not have it there
void appendPiece(QTextCursor& cursor, const QTextBlock& block, int offset, const QString& text,
                 const QTextCharFormat& mark) {
    if (!block.isValid() || QStringView(block.text()).mid(offset, text.size()) != text) {
        cursor.insertText(text, mark);
        return;
    }
    const int from = block.position() + offset;
    const int to = from + static_cast<int>(text.size());
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid()) {
            continue;
        }
        const int start = std::max(fragment.position(), from);
        const int end = std::min(fragment.position() + fragment.length(), to);
        if (start < end) {
            cursor.insertText(fragment.text().mid(start - fragment.position(), end - start),
                              shownFormat(fragment.charFormat(), mark));
        }
    }
}

}  // namespace

ComparisonRange VersionComparison::olderRange(int from, int to) const {
    if (to < from) {
        std::swap(from, to);
    }
    // The first character of the version at or after from, and the one after the last before to
    int start = -1;
    int end = -1;
    for (const OlderPiece& piece : olderPieces) {
        if (start < 0 && piece.end > from) {
            start = piece.older + std::max(0, from - piece.start);
        }
        if (piece.start < to) {
            end = piece.older + std::min(to, piece.end) - piece.start;
        }
    }
    if (start < 0 || end < 0) {
        return {};
    }
    // The end of the last paragraph is the end of the document
    end = std::min(end, olderLength);
    return end > start ? ComparisonRange{.start = start, .end = end} : ComparisonRange{};
}

namespace {

/// @brief A paragraph of a version; none for a number below 0
QTextBlock blockOf(const QTextDocument& document, int number) {
    return number >= 0 ? document.findBlockByNumber(number) : QTextBlock();
}

/// @brief Writes the comparison of two versions paragraph by paragraph
///
/// The changes are as core::diffTexts() counts them: deleted and added pieces next to each
/// other, going on in the next paragraph when both are deleted or added whole.
class ComparisonWriter {
public:
    ComparisonWriter(QTextCursor& cursor, VersionComparison& comparison,
                     const ComparisonColors& colors)
        : m_cursor(&cursor), m_comparison(&comparison) {
        m_deletedMark.setFontStrikeOut(true);
        m_deletedMark.setForeground(colors.deleted);
        m_addedMark.setFontUnderline(true);
        m_addedMark.setForeground(colors.added);
    }

    /// @brief A paragraph of the comparison, from its paragraph in each version (none: it is
    ///        not in that version)
    void add(const DiffParagraph& paragraph, const QTextBlock& olderBlock,
             const QTextBlock& newerBlock) {
        startParagraph(newerBlock.isValid() ? newerBlock : olderBlock);
        const bool whole = paragraph.older < 0 || paragraph.newer < 0;
        if (!(whole && m_lastWhole)) {
            m_inChange = false;
        }
        m_lastWhole = whole;
        if (paragraph.pieces.isEmpty()) {  // an empty paragraph
            if (whole && !m_inChange) {
                m_comparison->changes.append({.start = m_cursor->position(),
                                              .end = m_cursor->position()});
            }
            m_inChange = whole;
        }
        m_olderOffset = 0;
        m_newerOffset = 0;
        for (const DiffPiece& piece : paragraph.pieces) {
            addPiece(piece, olderBlock, newerBlock);
        }
        // A whole paragraph in a change: the change goes on in the next one when it is whole
        if (whole && m_inChange && !m_comparison->changes.isEmpty()) {
            m_comparison->changes.last().end = m_cursor->position();
        }
        // The end of a paragraph of the version is its end in the comparison too
        if (olderBlock.isValid()) {
            m_comparison->olderPieces.append({.start = m_cursor->position(), .end = m_cursor->position() + 1,
                                             .older = olderBlock.position() + olderBlock.length() - 1});
        }
    }

private:
    /// A paragraph in the formats of @p look (the newer version's, or the older one's)
    void startParagraph(const QTextBlock& look) {
        const QTextBlockFormat blockFormat = look.blockFormat();
        const QTextCharFormat blockCharFormat = shownFormat(look.charFormat(), {});
        if (m_first) {
            m_cursor->setBlockFormat(blockFormat);
            m_cursor->setBlockCharFormat(blockCharFormat);
            m_first = false;
        } else {
            m_cursor->insertBlock(blockFormat, blockCharFormat);
        }
    }

    void addPiece(const DiffPiece& piece, const QTextBlock& olderBlock,
                  const QTextBlock& newerBlock) {
        const int start = m_cursor->position();
        const int length = static_cast<int>(piece.text.size());
        switch (piece.kind) {
        case DiffPiece::Kind::Same:
            appendPiece(*m_cursor, newerBlock, m_newerOffset, piece.text, {});
            addOlderPiece(start, olderBlock);
            m_olderOffset += length;
            m_newerOffset += length;
            m_inChange = false;
            return;
        case DiffPiece::Kind::Deleted:
            appendPiece(*m_cursor, olderBlock, m_olderOffset, piece.text, m_deletedMark);
            addOlderPiece(start, olderBlock);
            m_olderOffset += length;
            break;
        case DiffPiece::Kind::Added:
            appendPiece(*m_cursor, newerBlock, m_newerOffset, piece.text, m_addedMark);
            m_newerOffset += length;
            break;
        }
        markChange(start);
    }

    /// The piece of the comparison from @p start to here is a piece of the older version
    void addOlderPiece(int start, const QTextBlock& olderBlock) {
        m_comparison->olderPieces.append({.start = start,
                                          .end = m_cursor->position(),
                                          .older = olderBlock.position() + m_olderOffset});
    }

    /// A deleted or added piece from @p start to here: a change, or the change it goes on
    void markChange(int start) {
        if (m_inChange && !m_comparison->changes.isEmpty()) {
            m_comparison->changes.last().end = m_cursor->position();
        } else {
            m_comparison->changes.append({.start = start, .end = m_cursor->position()});
            m_inChange = true;
        }
    }

    QTextCursor* m_cursor;              ///< Not null: the cursor outlives the writer
    VersionComparison* m_comparison;    ///< Not null: the comparison written
    QTextCharFormat m_deletedMark;      ///< The look of a deleted piece
    QTextCharFormat m_addedMark;        ///< The look of an added piece
    bool m_inChange = false;            ///< The last piece written is a change
    bool m_lastWhole = false;           ///< The last paragraph is deleted or added whole
    bool m_first = true;                ///< No paragraph is written yet
    int m_olderOffset = 0;              ///< In the paragraph of the older version
    int m_newerOffset = 0;              ///< In the paragraph of the newer version
};

}  // namespace

VersionComparison compareVersions(const QString& olderKml, const QString& newerKml,
                                  const ComparisonColors& colors) {
    QTextDocument older;
    readKmlInto(older, olderKml);
    QTextDocument newer;
    readKmlInto(newer, newerKml);
    const core::TextDiff diff = core::diffTexts(paragraphsOf(older), paragraphsOf(newer));

    VersionComparison comparison;
    comparison.deletedWords = diff.deletedWords;
    comparison.addedWords = diff.addedWords;
    comparison.olderLength = older.characterCount() - 1;

    QTextDocument shown;
    shown.setUndoRedoEnabled(false);
    setTabGuidesOf(shown, tabGuidesOf(newer));  // its lines as the newer version has them
    QTextCursor cursor(&shown);
    cursor.beginEditBlock();
    ComparisonWriter writer(cursor, comparison, colors);
    for (const DiffParagraph& paragraph : diff.paragraphs) {
        writer.add(paragraph, blockOf(older, paragraph.older), blockOf(newer, paragraph.newer));
    }
    cursor.endEditBlock();

    comparison.kml = KmlSerializer().toKml(&shown);
    return comparison;
}

QString kmlFragment(const QString& kml, int from, int to) {
    QTextDocument document;
    readKmlInto(document, kml);
    const int last = document.characterCount() - 1;
    from = std::clamp(from, 0, last);
    to = std::clamp(to, 0, last);
    if (to <= from) {
        return QString();
    }
    return KmlSerializer().toKml(&document, from, to);
}

}  // namespace kalahari::editor
