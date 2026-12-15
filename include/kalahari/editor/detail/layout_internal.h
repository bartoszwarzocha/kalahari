// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file layout_internal.h
/// @brief KalahariTextDocumentLayout: what its sources share of the lines, the tables and the
///        list of figures (included only by the layout's sources)

#ifndef KALAHARI_EDITOR_DETAIL_LAYOUT_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_LAYOUT_INTERNAL_H

#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/text_captions.h>

#include <QFont>
#include <QString>
#include <QTextBlock>
#include <QTextLayout>
#include <QTextTable>
#include <QtGlobal>

#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace layout {

/// @brief Extent Qt itself uses for an "everything" update rect
inline constexpr qreal UNBOUNDED_EXTENT = 1000000000.0;

/// @brief The least line spacing multiplier accepted
inline constexpr qreal MIN_LINE_SPACING = 0.5;

/// @brief The greatest line spacing multiplier accepted
inline constexpr qreal MAX_LINE_SPACING = 4.0;

/// @brief Opacity of the lines and labels of the objects, over the color of the text
///        (QColor's alpha is a float)
inline constexpr float OBJECT_LINE_OPACITY = 0.6F;

/// @brief Extra space a line gets from the line spacing; whole pixels, so that lines stay on
///        the pixel grid (Qt rounds line heights up to whole pixels too)
inline qreal extraLeading(qreal lineHeight, qreal lineSpacing) {
    return std::round(lineHeight * (lineSpacing - 1.0));
}

/// @brief Part of the extra leading that goes above the line (the rest goes below it)
inline qreal leadingAbove(qreal extra) {
    return std::floor(extra / 2);
}

/// @brief The row of the cell of a table holding a block
inline int rowOfBlock(const QTextTable& table, const QTextBlock& block) {
    return table.cellAt(block.position()).row();
}

/// @brief The rows of a table laid out together with rows [firstRow, lastRow]
///
/// A row is as high as its highest cell, so it goes with the rows its cells span. The
/// heights of the head (its header rows with the first row below them, and the rows their
/// cells span) give the space the header rows keep below them and the height of the header
/// repeated on each page: the head goes with every row touching it, and with the row below
/// it, whose page flow entry gives the others that height (tableHeader()).
std::pair<int, int> tableBand(const QTextTable& table, int firstRow, int lastRow);

/// @brief The first and the last block of rows [firstRow, lastRow] of a table, no cell
///        spanning into them from the other rows
std::pair<QTextBlock, QTextBlock> bandBlocks(const QTextTable& table, int firstRow, int lastRow);

/// @brief Lay out a text in one line without a width, with the font's design metrics (as
///        the lines of the text measure it)
void layOutUnwrapped(QTextLayout& text);

/// @brief @p font at @p scale times its size, in its own unit (points, else pixels)
QFont scaledFont(QFont font, qreal scale);

}  // namespace layout

/// @brief The rows of a list of figures as its object places them
struct KalahariTextDocumentLayout::FigureListPlacement {
    QString signature;       ///< The rows they were placed for (their texts and places)
    qreal width = -1.0;      ///< The width they were placed on
    QFont font;              ///< The font they were laid out in
    qreal lineHeight = 0.0;  ///< The distance of the lines of a row
    qreal spacing = 0.0;     ///< The space between the rows

    /// @brief A row laid out on the width
    struct Row {
        FigureListRow row;                  ///< What it shows
        std::unique_ptr<QTextLayout> text;  ///< Its lines
        qreal top = 0.0;                    ///< Its top in the object, without pages
        qreal height = 0.0;                 ///< Its height
    };
    std::vector<Row> rows;    ///< The rows in order
    bool noCaptions = false;  ///< One row that says the book has no captions
    qreal height = 0.0;       ///< The height of all the rows, without pages
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_DETAIL_LAYOUT_INTERNAL_H
