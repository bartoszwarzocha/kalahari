// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file line_width_box.h
/// @brief The list of the widths of a border's line, in points
///
/// The widths are those Word offers for borders (0.25 pt to 6 pt). A width that is not among
/// them, read from a book or from a file of another program, gets an entry of its own in its
/// place among the others, so that the list shows what the border has. The Image Properties
/// and the Table Properties windows use it.

#ifndef KALAHARI_GUI_WIDGETS_LINE_WIDTH_BOX_H
#define KALAHARI_GUI_WIDGETS_LINE_WIDTH_BOX_H

#include <QComboBox>

namespace kalahari::gui {

/// @brief A list of the widths of a border's line, with a width of its own in its place
class LineWidthBox : public QComboBox {
    Q_OBJECT

public:
    /// @brief The list of the widths, the first one chosen
    explicit LineWidthBox(QWidget* parent = nullptr);

    /// @brief Choose @p points: the width of the list within 0.005 pt of it, or a width of its
    ///        own, put among the others in its place
    void setLineWidth(double points);

    /// @brief The chosen width, in points
    [[nodiscard]] double lineWidth() const;

signals:
    /// @brief The chosen width changed: by the writer or by setLineWidth()
    void lineWidthChanged(double points);
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_WIDGETS_LINE_WIDTH_BOX_H
