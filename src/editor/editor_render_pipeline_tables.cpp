// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_tables.cpp
/// @brief Render pipeline: the grids of the tables (the backgrounds of their cells, the
///        selected cells, their borders and faint lines) and the copies of their header rows

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/character_format.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/text_tables.h>

#include <QColor>
#include <QLineF>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <Qt>
#include <QtGlobal>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// A line of the grid of a table: a border, or a faint line where the table has none
struct GridEdge {
    QLineF line;
    bool border = false;
};

/// The pen style of the borders' lines
Qt::PenStyle penStyleOf(BorderStyle style) {
    switch (style) {
        case BorderStyle::Dashed:
            return Qt::DashLine;
        case BorderStyle::Dotted:
            return Qt::DotLine;
        case BorderStyle::Solid:
        case BorderStyle::Double:
            break;
    }
    return Qt::SolidLine;
}

/// The pen of the borders: in their style and color (Automatic: @p automatic), @p width wide;
/// the two lines of a double one half as wide
QPen borderPenOf(const TableBorders& borders, const QColor& automatic, double width) {
    const bool doubled = borders.style == BorderStyle::Double;
    QPen pen(borders.color.isValid() ? borders.color : automatic,
             doubled ? std::max(1.0, std::round(width / 2)) : width);
    pen.setCapStyle(Qt::FlatCap);
    pen.setStyle(penStyleOf(borders.style));
    return pen;
}

/// The parts of a row on the pages, in the text: top and bottom (its whole height where it has
/// no parts of its own)
std::vector<std::pair<double, double>> rowParts(const TableGrid& grid, int row) {
    const auto index = static_cast<size_t>(row);
    if (index < grid.rowParts.size() && !grid.rowParts[index].empty()) {
        return grid.rowParts[index];
    }
    return {{grid.rowTops[index], grid.rowTops[index] + grid.rowHeights[index]}};
}

/// Whether @p selected selects @p cell
bool isSelected(const TableGridCell& cell, const std::optional<TableCellSelection>& selected) {
    return selected && cell.row >= selected->firstRow && cell.row <= selected->lastRow &&
           cell.column >= selected->firstColumn && cell.column <= selected->lastColumn;
}

/// The height of a table's header rows (document units)
double headerHeight(const TableGrid& grid) {
    const size_t rows =
        std::min(static_cast<size_t>(std::max(grid.headerRows, 0)), grid.rowHeights.size());
    return std::accumulate(grid.rowHeights.cbegin(),
                           std::next(grid.rowHeights.cbegin(), static_cast<std::ptrdiff_t>(rows)),
                           0.0);
}

/// Draws the rows of a table's grid down to a row, a shift lower in the text (a copy of its
/// header): the backgrounds of its cells (of the header rows: a shade of the settings), the
/// selected cells, its borders and the faint lines where it has none, in whole pixels, each
/// part of a row on its page (mirror margins: with its margins)
class GridPainter {
public:
    GridPainter(const EditorRenderPipeline& pipeline, const TableGrid& grid, int lastRow,
                double shift);

    /// Draw it, the cells of @p selected in the color of the selection
    void paint(QPainter& painter, const std::optional<TableCellSelection>& selected) const;

private:
    [[nodiscard]] double widgetX(double x, double y) const;
    [[nodiscard]] double widgetY(double y) const;

    /// The parts of a cell on the pages, in the widget: its rows' parts, those that touch
    /// joined, each as wide as the cell on the page of its top
    [[nodiscard]] std::vector<QRectF> areasOf(const TableGridCell& cell) const;

    /// The background of a cell: its own (on dark paper darker, as a highlight of the text, so
    /// the text stays readable), else the shade of the header rows; invalid: none
    [[nodiscard]] QColor backgroundOf(const TableGridCell& cell) const;

    /// The edges of part @p part of the @p parts of a cell, each a border where the table has
    /// its kind of lines; between the parts on two pages the edges of the table
    [[nodiscard]] std::array<GridEdge, 4> edgesOf(const TableGridCell& cell, const QRectF& area,
                                                  size_t part, size_t parts) const;

    /// Draw the edges of a cell's parts, the faint ones first so the borders cover them
    void drawEdges(QPainter& painter, const TableGridCell& cell,
                   const std::vector<QRectF>& areas) const;

    void drawEdge(QPainter& painter, const GridEdge& edge) const;

    const EditorRenderPipeline* m_pipeline;
    const TableGrid* m_grid;
    int m_lastRow;
    double m_shift;
    int m_columns;
    int m_rows;
    double m_lineWidth;  ///< Of the borders, in whole pixels
    bool m_doubled;
    QPen m_borderPen;
    QPen m_faintPen;
};

GridPainter::GridPainter(const EditorRenderPipeline& pipeline, const TableGrid& grid,
                         int lastRow, double shift)
    : m_pipeline(&pipeline),
      m_grid(&grid),
      m_lastRow(lastRow),
      m_shift(shift),
      m_columns(static_cast<int>(grid.columnEdges.size()) - 1),
      m_rows(static_cast<int>(grid.rowTops.size())),
      m_lineWidth(std::max(1.0, std::round(grid.borderWidth *
                                            pipeline.context().computed.viewScale))),
      m_doubled(grid.borders.style == BorderStyle::Double),
      m_borderPen(borderPenOf(grid.borders, pipeline.context().colors.tableLines, m_lineWidth)),
      m_faintPen(pipeline.context().colors.tableGridlines, 0, Qt::DotLine) {}

void GridPainter::paint(QPainter& painter,
                        const std::optional<TableCellSelection>& selected) const {
    const QColor& selection = m_pipeline->context().colors.selection;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (const TableGridCell& cell : m_grid->cells) {
        const std::vector<QRectF> areas =
            cell.row <= m_lastRow ? areasOf(cell) : std::vector<QRectF>{};
        const QColor background = backgroundOf(cell);
        const bool cellSelected = isSelected(cell, selected);
        for (const QRectF& area : areas) {
            if (background.isValid()) {
                painter.fillRect(area, background);
            }
            if (cellSelected) {
                painter.fillRect(area, selection);
            }
        }
        drawEdges(painter, cell, areas);
    }
    painter.restore();
}

double GridPainter::widgetX(double x, double y) const {
    return std::round(m_pipeline->documentToWidget(QPointF(x, y + m_shift)).x());
}

double GridPainter::widgetY(double y) const {
    return std::round(m_pipeline->documentToWidget(QPointF(0.0, y + m_shift)).y());
}

std::vector<QRectF> GridPainter::areasOf(const TableGridCell& cell) const {
    // The parts with their top in the text, which tells their page
    struct Part {
        double top = 0.0;
        double bottom = 0.0;
        double documentTop = 0.0;
    };
    std::vector<Part> parts;
    const int lastRow = std::min({cell.row + cell.rows, m_rows, m_lastRow + 1}) - 1;
    for (int row = cell.row; row <= lastRow; ++row) {
        for (const auto& [top, bottom] : rowParts(*m_grid, row)) {
            const double widgetTop = widgetY(top);
            const double widgetBottom = widgetY(bottom);
            if (widgetBottom <= widgetTop) {
                continue;
            }
            if (!parts.empty() && std::abs(parts.back().bottom - widgetTop) < 1.0) {
                parts.back().bottom = widgetBottom;
            } else {
                parts.push_back({.top = widgetTop, .bottom = widgetBottom, .documentTop = top});
            }
        }
    }

    const auto firstEdge = static_cast<size_t>(cell.column);
    const auto lastEdge = static_cast<size_t>(std::min(cell.column + cell.columns, m_columns));
    std::vector<QRectF> areas;
    areas.reserve(parts.size());
    for (const Part& part : parts) {
        const double left = widgetX(m_grid->columnEdges[firstEdge], part.documentTop);
        const double right = widgetX(m_grid->columnEdges[lastEdge], part.documentTop);
        areas.emplace_back(left, part.top, right - left, part.bottom - part.top);
    }
    return areas;
}

QColor GridPainter::backgroundOf(const TableGridCell& cell) const {
    const RenderColors& colors = m_pipeline->context().colors;
    if (cell.background.isValid()) {
        return isDarkPaper(colors.background) ? darkenedForDarkPaper(cell.background, colors.text)
                                              : cell.background;
    }
    return cell.row < m_grid->headerRows ? colors.tableHeader : QColor();
}

std::array<GridEdge, 4> GridPainter::edgesOf(const TableGridCell& cell, const QRectF& area,
                                             size_t part, size_t parts) const {
    const TableBorders& borders = m_grid->borders;
    const int lastColumn = std::min(cell.column + cell.columns, m_columns);
    const bool left = borders.has(cell.column == 0 ? BORDER_LEFT : BORDER_COLUMNS);
    const bool right = borders.has(lastColumn == m_columns ? BORDER_RIGHT : BORDER_COLUMNS);
    // A part on a next page starts at the top of the table there, under the repeated header
    // rows if there are any, and a part that goes on to a next page ends at the bottom there
    const bool atTop = part == 0 ? cell.row == 0 : m_grid->headerRows == 0;
    const bool atBottom = part + 1 < parts || cell.row + cell.rows >= m_rows;
    const bool top = borders.has(atTop ? BORDER_TOP : BORDER_ROWS);
    const bool bottom = borders.has(atBottom ? BORDER_BOTTOM : BORDER_ROWS);
    return {{
        {.line = QLineF(area.topLeft(), area.bottomLeft()), .border = left},
        {.line = QLineF(area.topRight(), area.bottomRight()), .border = right},
        {.line = QLineF(area.topLeft(), area.topRight()), .border = top},
        {.line = QLineF(area.bottomLeft(), area.bottomRight()), .border = bottom},
    }};
}

void GridPainter::drawEdges(QPainter& painter, const TableGridCell& cell,
                            const std::vector<QRectF>& areas) const {
    std::vector<GridEdge> edges;
    edges.reserve(areas.size() * 4);
    for (size_t part = 0; part < areas.size(); ++part) {
        const std::array<GridEdge, 4> partEdges = edgesOf(cell, areas[part], part, areas.size());
        edges.insert(edges.end(), partEdges.cbegin(), partEdges.cend());
    }
    for (const bool borders : {false, true}) {
        for (const GridEdge& edge : edges) {
            if (edge.border == borders) {
                drawEdge(painter, edge);
            }
        }
    }
}

void GridPainter::drawEdge(QPainter& painter, const GridEdge& edge) const {
    if (!edge.border && m_faintPen.color().alpha() == 0) {
        return;  // a printed page has no faint lines
    }
    painter.setPen(edge.border ? m_borderPen : m_faintPen);
    if (!edge.border || !m_doubled) {
        painter.drawLine(edge.line);
        return;
    }
    // A double border: two lines, a line's width apart
    const double gap = std::max(1.0, m_lineWidth);
    const QPointF offset = qFuzzyIsNull(edge.line.dy()) ? QPointF(0.0, gap) : QPointF(gap, 0.0);
    painter.drawLine(edge.line.translated(-offset));
    painter.drawLine(edge.line.translated(offset));
}

}  // namespace

void EditorRenderPipeline::renderTables(QPainter* painter, const std::vector<TableGrid>& tables,
                                        const std::optional<TableCellSelection>& selected) const {
    for (const TableGrid& grid : tables) {
        const auto rows = static_cast<int>(grid.rowTops.size());
        if (grid.columnEdges.size() < 2 || rows < 1) {
            continue;
        }
        const bool selectedHere = selected && selected->tableFirstParagraph == grid.firstParagraph;
        GridPainter(*this, grid, rows - 1, 0.0)
            .paint(*painter, selectedHere ? selected : std::nullopt);
        // The copies of its header rows at the top of the pages it goes on to
        for (const double top : grid.headerRepeats) {
            GridPainter(*this, grid, grid.headerRows - 1, top - grid.rowTops.front())
                .paint(*painter, std::nullopt);
        }
    }
}

void EditorRenderPipeline::renderHeaderCopies(QPainter* painter,
                                              const std::vector<TableGrid>& tables,
                                              const QRect& clipRect) {
    const double scale = m_context.computed.viewScale;
    for (const TableGrid& grid : tables) {
        if (grid.headerRepeats.empty() || grid.headerEnd <= grid.firstParagraph ||
            grid.rowTops.empty()) {
            continue;
        }
        const size_t last = std::min(grid.headerEnd, m_textSource->paragraphCount()) - 1;
        m_textSource->ensureLayouted(grid.firstParagraph, last);
        const double height = headerHeight(grid);
        for (const double top : grid.headerRepeats) {
            const double copyShift = top - grid.rowTops.front();
            const double widgetTop = documentToWidget(QPointF(0.0, top)).y();
            if (widgetTop > clipRect.bottom() || widgetTop + (height * scale) < clipRect.top()) {
                continue;
            }
            for (size_t i = grid.firstParagraph; i <= last; ++i) {
                renderParagraph(painter, i, paragraphWidgetY(i) + (copyShift * scale), copyShift);
            }
        }
    }
}

}  // namespace kalahari::editor
