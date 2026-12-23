// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_types.h
/// @brief Common types for Kalahari text editor module (OpenSpec #00042)
///
/// This header provides forward declarations and basic types used throughout
/// the custom text editor implementation.

#ifndef KALAHARI_EDITOR_EDITOR_TYPES_H
#define KALAHARI_EDITOR_EDITOR_TYPES_H

#include <QString>
#include <QStringList>
#include <QTextFormat>
#include <QVector>

namespace kalahari::editor {

/// @brief Cursor position in document (paragraph + character offset)
struct CursorPosition {
    int paragraph = 0;   ///< Paragraph index (0-based)
    int offset = 0;      ///< Character offset within paragraph (0-based)

    bool operator==(const CursorPosition& other) const {
        return paragraph == other.paragraph && offset == other.offset;
    }

    bool operator!=(const CursorPosition& other) const {
        return !(*this == other);
    }

    bool operator<(const CursorPosition& other) const {
        if (paragraph != other.paragraph) {
            return paragraph < other.paragraph;
        }
        return offset < other.offset;
    }

    bool operator<=(const CursorPosition& other) const {
        return *this < other || *this == other;
    }

    bool operator>(const CursorPosition& other) const {
        return !(*this <= other);
    }

    bool operator>=(const CursorPosition& other) const {
        return !(*this < other);
    }
};

/// @brief Selection range in document (from start to end cursor)
struct SelectionRange {
    CursorPosition start;
    CursorPosition end;

    /// @brief Check if selection is empty (start == end)
    [[nodiscard]] bool isEmpty() const {
        return start == end;
    }

    /// @brief Check if selection spans multiple paragraphs
    [[nodiscard]] bool isMultiParagraph() const {
        return start.paragraph != end.paragraph;
    }

    /// @brief Normalize range so start <= end
    [[nodiscard]] SelectionRange normalized() const {
        if (start <= end) {
            return *this;
        }
        return {.start = end, .end = start};
    }
};

/// @brief How far apart the tab stops of a paragraph are
///
/// The stops are counted from where each line starts: on the first line of an indented
/// paragraph a tab at the start moves the text by one more indent.
enum class TabStops {
    Indent,  ///< Every first-line indent of the paragraph's style (LayoutTypography::tabIndent
             ///< in a style without one)
    Spaces,  ///< Every few spaces of the font of the paragraph's style
};

/// @brief View typography applied when blocks are broken into lines
///
/// A view setting, not a block format: changing it re-lays out the text but does not
/// touch the document, its formats or the undo history, so it is never saved with a
/// chapter.
///
/// Lengths are pixels for a document font of @c referencePointSize. They scale with the
/// document's default font, so a larger font in the settings spaces the text out with it
/// (in the one relayout the font needs). A reference size of 0 uses the lengths as they
/// are.
struct LayoutTypography {
    qreal lineSpacing = 1.0;         ///< Multiplier of each line's natural height
    qreal paragraphSpacing = 0.0;    ///< Space below every paragraph
    qreal firstLineIndent = 0.0;     ///< Indent of the first line (left-aligned and justified paragraphs)
    qreal referencePointSize = 0.0;  ///< Font size the lengths are given for
    TabStops tabStops = TabStops::Indent;  ///< How far apart the tab stops are
    qreal tabIndent = 0.0;           ///< Between the tab stops of a style without a first-line
                                     ///< indent (TabStops::Indent); 0: Qt's default
    int tabSpaces = 4;               ///< Spaces between two tab stops (TabStops::Spaces)
    qreal pixelsPerMillimetre = 0.0;  ///< A millimetre in document units, for the tab guides
                                      ///< (tab_guides.h); 0: the text has no guides

    bool operator==(const LayoutTypography&) const = default;
};

/// @brief Page flow of a document layout: the text as a stack of page text areas
///
/// Text area i spans [i * pitch, i * pitch + textHeight) in document coordinates. The
/// space between two areas holds the bottom margin of one page, the gap and the top
/// margin of the next one, so no line is placed there. Without the flow (the continuous
/// views) the text is one endless text area, at least textHeight high, as the first page
/// is. Lengths in document units (the layout rounds them to whole pixels).
struct PageFlow {
    bool enabled = false;
    qreal pitch = 0.0;       ///< Distance between the tops of two consecutive text areas
    qreal textHeight = 0.0;  ///< Height of one text area
    /// How far below the top of the first text area the text starts: it goes on on the page
    /// of a text before it (a book exported to PDF or printed); 0: at the top
    qreal firstPageTop = 0.0;

    bool operator==(const PageFlow&) const = default;
};

/// @brief What the numbers on the margin count before a paragraph
struct MarginCounts {
    int lines = 0;       ///< Lines of every block: also of headings, objects, empty paragraphs
    int paragraphs = 0;  ///< Paragraphs with text: no headings, objects or empty paragraphs

    bool operator==(const MarginCounts&) const = default;
};

/// @brief What a mark beside a paragraph stands for
enum class ParagraphMarkKind {
    Materials,  ///< The paperclip of the materials linked with the paragraph, and the signs
                ///< of the cards linked with it (ParagraphMark::icon)
    Clippings,  ///< The scissors of the clippings cut from the paragraph
};

/// @brief A mark beside a paragraph, in the left margin of the page: the paperclip of the
/// materials linked with the paragraph, the sign of a kind of the cards linked with it, or the
/// scissors of the clippings cut from it
struct ParagraphMark {
    int paragraph = 0;   ///< The paragraph (0-based)
    QStringList ids;     ///< What it names: the ids of the materials, the cards or the
                         ///< clippings, in their order
    QStringList titles;  ///< What the tooltip and the menu call them: the titles of the
                         ///< materials or the cards; of a clipping, its title, its words and
                         ///< its time
    QString icon{};      ///< The cards' sign it shows, of the icons of the cards
                         ///< (BookEditor::setParagraphMarks()); empty: the paperclip of the
                         ///< materials
    ParagraphMarkKind kind = ParagraphMarkKind::Materials;  ///< What it stands for

    bool operator==(const ParagraphMark&) const = default;
};

/// @brief Alignment of a paragraph without one of its own: justified (Qt leaves the last
/// line of a justified paragraph at its leading edge)
inline constexpr Qt::Alignment DEFAULT_PARAGRAPH_ALIGNMENT = Qt::AlignJustify;

/// @brief The horizontal alignment a block format sets itself, none without one
///
/// QTextBlockFormat::alignment() reports Qt::AlignLeft for a block without an alignment,
/// so left alignment set on purpose could not be told from none.
inline Qt::Alignment ownAlignment(const QTextBlockFormat& format) {
    return Qt::Alignment(format.intProperty(QTextFormat::BlockAlignment)) &
           Qt::AlignHorizontal_Mask;
}

/// @brief The alignment a paragraph is shown with: its own, or the default without one
inline Qt::Alignment effectiveAlignment(Qt::Alignment own) {
    own &= Qt::AlignHorizontal_Mask;
    if (!own) {
        return DEFAULT_PARAGRAPH_ALIGNMENT;
    }
    return own;
}

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_EDITOR_TYPES_H
