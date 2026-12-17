// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_info_bar.cpp
/// @brief DocumentCoordinator: the info bar under the tabs - the file outside the book in front,
///        the book open read-only, and the notices of what was just done

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/project_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/widgets/standalone_info_bar.h"

#include <QString>

#include <functional>
#include <utility>

namespace kalahari::gui {

using documents::EditorKind;
using documents::editorKind;

void DocumentCoordinator::setInfoBarAllowed(bool allowed) {
    m_infoBarAllowed = allowed;
    updateStandaloneInfoBar();
}

void DocumentCoordinator::showNotice(EditorPanel* editor, const QString& message,
                                     const QString& actionText, const QString& actionToolTip,
                                     std::function<void()> action) {
    if (editor == nullptr) {
        clearNotice();
        return;
    }
    showNotice(editor, message,
               NoticeAction{
                   .text = actionText, .toolTip = actionToolTip, .action = std::move(action)},
               NoticeAction{});
}

void DocumentCoordinator::showNotice(EditorPanel* editor, const QString& message,
                                     const NoticeAction& first, const NoticeAction& second) {
    clearNotice();
    if (editor != nullptr && editor->getBookEditor() == nullptr) {
        return;
    }
    m_notice.message = message;
    m_notice.first = first;
    m_notice.second = second;
    if (editor == nullptr) {
        // Of the book, under any tab
        m_notice.anyTab = true;
        updateStandaloneInfoBar();
        return;
    }
    m_notice.editor = editor;
    // What it says is true until the text changes
    m_notice.changed = connect(editor->getBookEditor(), &editor::BookEditor::contentChanged, this,
                               [this]() {
                                   clearNotice();
                                   updateStandaloneInfoBar();
                               });
    m_notice.closed = connect(editor, &QObject::destroyed, this, [this]() { clearNotice(); });
    updateStandaloneInfoBar();
}

bool DocumentCoordinator::hasNotice(const EditorPanel* editor) const {
    return editor != nullptr && m_notice.editor == editor;
}

void DocumentCoordinator::showBookOpenHere() {
    clearNotice();
    if (!m_book.isProjectOpen()) {
        return;
    }
    m_notice.anyTab = true;
    //: The info bar of the window that has the book the writer wanted to open again, from
    //: another window. %1: the title of the book. In Polish: Książka „%1” jest już otwarta –
    //: w tym oknie.
    m_notice.message = tr("The book \"%1\" is already open – in this window.").arg(openBookTitle());
    updateStandaloneInfoBar();
}

void DocumentCoordinator::clearNotice() {
    disconnect(m_notice.changed);
    disconnect(m_notice.closed);
    m_notice.changed = QMetaObject::Connection();
    m_notice.closed = QMetaObject::Connection();
    m_notice.editor = nullptr;
    m_notice.anyTab = false;
    m_notice.message.clear();
    m_notice.first = NoticeAction{};
    m_notice.second = NoticeAction{};
}

void DocumentCoordinator::updateStandaloneInfoBar() {
    EditorPanel* editor = getCurrentEditor();
    const bool fileInFront =
        editor != nullptr && editorKind(m_book, editor) == EditorKind::StandaloneFile;
    const auto& pm = m_book;

    // A notice of what was just done to the text in front, or to the window
    if (m_infoBarAllowed &&
        ((editor != nullptr && m_notice.editor == editor) || m_notice.anyTab)) {
        m_standaloneInfoBar->showNotice(m_notice.message, m_notice.first.text,
                                        m_notice.first.toolTip, m_notice.second.text,
                                        m_notice.second.toolTip);
        m_standaloneInfoBar->show();
        return;
    }

    // A book open read-only says why under every tab but a file outside it, which says what
    // the file is: also under the Dashboard and without a tab
    if (m_infoBarAllowed && !fileInFront && !m_readOnlyBarDismissed) {
        const QString readOnly = readOnlyBookMessage(m_book);
        if (!readOnly.isEmpty()) {
            m_standaloneInfoBar->showReadOnlyBook(readOnly);
            m_standaloneInfoBar->show();
            return;
        }
    }

    if (!m_infoBarAllowed || !fileInFront || editor->property("infoBarDismissed").toBool()) {
        m_standaloneInfoBar->hide();
        return;
    }

    const QString path = editor->property("standaloneFilePath").toString();
    m_standaloneInfoBar->setFilePath(path);
    const bool bookOpen = pm.isProjectOpen();
    if (path.isEmpty()) {
        // A new file: Save asks where it goes and in which format
        //: The info bar of a new file that has no file yet. In Polish: Nowy plik – jeszcze
        //: niezapisany
        m_standaloneInfoBar->setMessage(tr("New file – not saved yet"));
    } else if (bookOpen) {
        m_standaloneInfoBar->setMessage(tr("This file is not part of the open book."));
    } else {
        m_standaloneInfoBar->setMessage(
            tr("This file is not part of a book. Some features are not available."));
    }
    // Without a book, Add to Book could only say that one must be opened first; a book open
    // read-only takes no file
    m_standaloneInfoBar->setBookOpen(bookOpen, pm.isReadOnly());
    m_standaloneInfoBar->show();
}

} // namespace kalahari::gui
