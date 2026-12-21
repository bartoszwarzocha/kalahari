// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file status_bar_page.cpp
/// @brief The page and the zoom of the document in front, in the status bar

#include "kalahari/gui/widgets/status_bar_page.h"

#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/panels/editor_panel.h"

#include <QFrame>
#include <QLabel>
#include <QStatusBar>
#include <QString>
#include <QtGlobal>

namespace kalahari::gui {

namespace {

/// @brief A label of the status bar's right side, hidden until there is something to show
QLabel* addLabel(QStatusBar* statusBar, int minimumWidth) {
    auto* label = new QLabel(statusBar);
    label->setFrameStyle(QFrame::NoFrame);
    label->setMinimumWidth(minimumWidth);
    statusBar->addPermanentWidget(label);
    label->hide();
    return label;
}

}  // namespace

StatusBarPage::StatusBarPage(QStatusBar* statusBar, QObject* parent)
    : QObject(parent),
      m_page(addLabel(statusBar, PAGE_WIDTH)),
      m_zoom(addLabel(statusBar, ZOOM_WIDTH)) {}

void StatusBarPage::showEditor(const EditorPanel* editor) {
    const editor::BookEditor* bookEditor = editor != nullptr ? editor->getBookEditor() : nullptr;
    if (bookEditor == nullptr) {
        m_page->hide();
        m_zoom->hide();
        return;
    }
    show(editor->pageStatus(), bookEditor->zoomFactor());
}

void StatusBarPage::show(const QString& page, double zoom) {
    m_page->setText(page);
    m_page->setVisible(!page.isEmpty());
    //: The zoom in the status bar: 125%. In Polish: %1%
    m_zoom->setText(tr("%1%").arg(qRound(zoom * 100.0)));
    m_zoom->show();
}

} // namespace kalahari::gui
