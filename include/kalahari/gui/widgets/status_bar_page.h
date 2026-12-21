// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file status_bar_page.h
/// @brief The page and the zoom of the document in front, in the status bar

#ifndef KALAHARI_GUI_WIDGETS_STATUS_BAR_PAGE_H
#define KALAHARI_GUI_WIDGETS_STATUS_BAR_PAGE_H

#include <QObject>

class QLabel;
class QStatusBar;
class QString;

namespace kalahari::gui {

class EditorPanel;

/// @brief The page and the zoom of the document in front, in the status bar
///
/// Two labels on the right of the status bar of the book window and of a window of its own:
/// "Page 3 of 12" of the cursor in the Page Layout view (or the page of a PDF file in its
/// preview), and the zoom. Both are hidden without a document in front.
class StatusBarPage : public QObject {
    Q_OBJECT

public:
    /// @brief The width of the page label, in pixels
    static constexpr int PAGE_WIDTH = 110;

    /// @brief The width of the zoom label, in pixels
    static constexpr int ZOOM_WIDTH = 60;

    /// @brief Add the labels to the right of @p statusBar (hidden until something is shown)
    explicit StatusBarPage(QStatusBar* statusBar, QObject* parent = nullptr);

    /// @brief The page of the cursor and the zoom of the editor of @p editor (nullptr, or a
    ///        panel without an editor: both hidden)
    void showEditor(const EditorPanel* editor);

    /// @brief @p page (empty: the page label is hidden) and the zoom @p zoom (1.0: 100%)
    void show(const QString& page, double zoom);

    /// @brief The label of the page
    [[nodiscard]] QLabel* pageLabel() const { return m_page; }

    /// @brief The label of the zoom
    [[nodiscard]] QLabel* zoomLabel() const { return m_zoom; }

private:
    QLabel* m_page;
    QLabel* m_zoom;
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_WIDGETS_STATUS_BAR_PAGE_H
