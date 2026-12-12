// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file print_sheet_preview.h
/// @brief SheetPreview: a side of a sheet as it comes out of the printer, in File > Print; used
///        only by the sources of the window

#ifndef KALAHARI_GUI_DIALOGS_DETAIL_PRINT_SHEET_PREVIEW_H
#define KALAHARI_GUI_DIALOGS_DETAIL_PRINT_SHEET_PREVIEW_H

#include "kalahari/editor/book_print.h"
#include "kalahari/gui/dialogs/print_book_dialog.h"

#include <QColor>
#include <QImage>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QWidget>

#include <functional>
#include <memory>

class QEvent;
class QKeyEvent;
class QPaintEvent;
class QResizeEvent;
class QScrollBar;
class QWheelEvent;

namespace kalahari::editor {
class BookPages;
}  // namespace kalahari::editor

namespace kalahari::gui::dialogs {

/// @brief A side of a sheet as it comes out of the printer, on the desk of the PDF preview:
///        the whole sheet, or as wide as the preview with a scroll bar beside it
class SheetPreview : public QWidget {
public:
    /// @brief What the preview shows
    struct Sheet {
        std::shared_ptr<const editor::BookPages> pages;  ///< Null: no sheet
        editor::SheetSide side;                           ///< The pages on the side
        QSizeF paper;                                     ///< As it lies, in points
        QRectF printable;                                 ///< In points
        editor::SheetOptions options;                     ///< How the pages lie on it
        bool gray = false;                                ///< In shades of gray
    };

    /// @brief An empty preview in @p parent; its desk and paper follow the theme
    explicit SheetPreview(QWidget* parent);

    /// @brief Tell @p handler the key the writer pressed: Page Up, Page Down, Home, End
    void setKeyHandler(std::function<void(int key)> handler);

    /// @brief The scroll bar beside the preview, for a sheet as wide as it
    void setScrollBar(QScrollBar* bar);

    /// @brief Show the whole sheet, or the sheet as wide as the preview
    void setZoom(PrintBookDialog::Zoom zoom);

    /// @brief Show @p sheet; another side of a sheet shows from its top
    void setSheet(Sheet sheet);

    /// @brief Show @p text in place of a sheet
    void setMessage(const QString& text);

    /// @brief What the preview says in place of a sheet; empty while it shows one
    [[nodiscard]] QString message() const { return m_message; }

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    /// @brief Whether a sheet shows
    [[nodiscard]] bool hasSheet() const;

    /// @brief Whether the sheet is as wide as the preview and higher than it
    [[nodiscard]] bool scrolls() const;

    /// @brief The sheet drawn again
    void redraw();

    /// @brief The scroll bar follows the sheet: shown with a sheet as wide as the preview,
    ///        which it scrolls when the sheet is higher
    void updateScrollBar();

    /// @brief Around the sheet: the desk of the PDF preview (Settings > Editor > Colors)
    [[nodiscard]] QColor deskColor() const;

    /// @brief Where the sheet shows: as large as the preview allows, in its middle; or as wide
    ///        as the preview, from the place of the scroll bar
    [[nodiscard]] QRect sheetRect() const;

    /// @brief The sheet drawn at @p size: the paper of the pages, the pages on it
    [[nodiscard]] QImage sheetImage(const QSize& size) const;

    std::function<void(int key)> m_keyHandler;  ///< Told Page Up, Page Down, Home, End
    Sheet m_sheet;
    QString m_message;
    PrintBookDialog::Zoom m_zoom = PrintBookDialog::Zoom::WholeSheet;
    QScrollBar* m_bar = nullptr;
    mutable QImage m_image;  ///< The sheet drawn at its size
};

}  // namespace kalahari::gui::dialogs

#endif  // KALAHARI_GUI_DIALOGS_DETAIL_PRINT_SHEET_PREVIEW_H
