// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator.cpp
/// @brief DocumentCoordinator: its connections to the parts of the window, the tab in front,
///        and what an editor tab shows (OpenSpec #00038 - Phase 7: Extract Document Operations
///        from MainWindow)

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/standalone_file.h"
#include "kalahari/editor/statistics_collector.h"  // IWYU pragma: keep (unique_ptr member)
#include "kalahari/editor/style_resolver.h"  // IWYU pragma: keep (unique_ptr member)
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/widgets/standalone_info_bar.h"

#include <QMainWindow>
#include <QMetaType>
#include <QTabWidget>
#include <QVariant>

#include <functional>
#include <utility>

// The file of a tab of a file outside the book is kept in a property of the tab
Q_DECLARE_METATYPE(kalahari::core::StandaloneFile)

namespace kalahari::gui {

namespace documents {

namespace {
constexpr const char* STANDALONE_FILE_PROPERTY = "standaloneFile";
}  // namespace

EditorKind editorKind(const core::ProjectManager& book, const EditorPanel* editor) {
    if (!editor->property("elementId").toString().isEmpty() && book.isProjectOpen()) {
        return EditorKind::ProjectChapter;
    }
    if (editor->property("isStandaloneFile").toBool()) {
        return EditorKind::StandaloneFile;
    }
    return EditorKind::Opening;
}

QList<EditorPanel*> editorsOfKind(const core::ProjectManager& book, QTabWidget& tabs,
                                 EditorKind kind) {
    QList<EditorPanel*> editors;
    for (QWidget* page : DocumentWindows::of(tabs).pages()) {
        auto* editor = qobject_cast<EditorPanel*>(page);
        if (editor != nullptr && editorKind(book, editor) == kind) {
            editors.append(editor);
        }
    }
    return editors;
}

core::StandaloneFile standaloneFileOf(const EditorPanel* editor) {
    return editor->property(STANDALONE_FILE_PROPERTY).value<core::StandaloneFile>();
}

void setStandaloneFile(EditorPanel* editor, const core::StandaloneFile& file) {
    editor->setProperty(STANDALONE_FILE_PROPERTY, QVariant::fromValue(file));
}

QString listKeyOf(const EditorPanel* editor) {
    const QString path = editor->property("standaloneFilePath").toString();
    return path.isEmpty() ? editor->property("newFileKey").toString() : path;
}

QString standaloneIconId(const QString& path) {
    return core::StandaloneFile::typeOf(path) == core::StandaloneFile::Type::Chapter
               ? QStringLiteral("template.chapter")
               : QStringLiteral("common.file");
}

}  // namespace documents

DocumentCoordinator::DocumentCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                         const WindowParts& window, WindowTitleUpdater updateTitle,
                                         HasUnsavedChangesGetter hasUnsavedChanges,
                                         QObject* parent)
    : QObject(parent),
      m_mainWindow(window.mainWindow),
      m_centralTabs(window.centralTabs),
      m_navigatorPanel(window.navigatorPanel),
      m_navigatorCoordinator(window.navigatorCoordinator),
      m_standaloneInfoBar(window.standaloneInfoBar),
      m_statusBar(window.statusBar),
      m_updateWindowTitle(std::move(updateTitle)),
      m_hasUnsavedChanges(std::move(hasUnsavedChanges)),
      m_book(book),
      m_commands(commands) {
    // Files opened outside the project: the info bar shows the file of the current tab,
    // and the navigator's "Other Files" open, add and drop them
    connect(&DocumentWindows::of(*m_centralTabs), &DocumentWindows::frontChanged,
            this, &DocumentCoordinator::updateStandaloneInfoBar);
    connect(m_standaloneInfoBar, &StandaloneInfoBar::dismissed, this, [this]() {
        if (m_standaloneInfoBar->showsNotice()) {
            clearNotice();  // closed for good: another notice comes with what is done next
            updateStandaloneInfoBar();
        } else if (m_standaloneInfoBar->showsReadOnlyBook()) {
            m_readOnlyBarDismissed = true;  // closed until a book opens again
        } else if (EditorPanel* editor = getCurrentEditor()) {
            editor->setProperty("infoBarDismissed", true);  // closed for this tab
        }
    });
    // A book open read-only can be exported, to a program that has its type
    connect(m_standaloneInfoBar, &StandaloneInfoBar::exportArchiveClicked, this,
            &DocumentCoordinator::onExportArchive);
    // A new file that no book can take is saved on the disk
    connect(m_standaloneInfoBar, &StandaloneInfoBar::saveAsClicked, this,
            &DocumentCoordinator::onSaveAsDocument);
    // The buttons of a notice: the notice goes, then the button's action is done
    const auto doNoticeAction = [this](bool second) {
        const std::function<void()> action =
            second ? m_notice.second.action : m_notice.first.action;
        clearNotice();
        updateStandaloneInfoBar();
        if (action) {
            action();
        }
    };
    connect(m_standaloneInfoBar, &StandaloneInfoBar::noticeActionClicked, this,
            [doNoticeAction]() { doNoticeAction(false); });
    connect(m_standaloneInfoBar, &StandaloneInfoBar::noticeSecondActionClicked, this,
            [doNoticeAction]() { doNoticeAction(true); });
    connect(m_navigatorPanel, &NavigatorPanel::standaloneFileSelected,
            this, &DocumentCoordinator::openStandaloneFile);
    connect(m_navigatorPanel, &NavigatorPanel::requestAddToProject,
            this, &DocumentCoordinator::addToProject);
    connect(m_navigatorPanel, &NavigatorPanel::requestRemoveStandaloneFile,
            this, &DocumentCoordinator::removeStandaloneFile);

    core::Logger::getInstance().debug("DocumentCoordinator created");
}

EditorPanel* DocumentCoordinator::getCurrentEditor() const {
    if (m_centralTabs == nullptr) {
        return nullptr;
    }
    // The text the keys went to last, also in a window of its own
    QWidget* currentWidget = DocumentWindows::of(*m_centralTabs).frontPage();
    return qobject_cast<EditorPanel*>(currentWidget);
}

} // namespace kalahari::gui
