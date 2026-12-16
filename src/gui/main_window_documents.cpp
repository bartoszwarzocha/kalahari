// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_documents.cpp
/// @brief The documents of the book window: the File menu, the tabs and the document in
///        front, the commands that follow it, closing a tab and the cursors of the chapters

#include "kalahari/gui/main_window.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/recent_books_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_types.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/gui/annotations_coordinator.h"
#include "kalahari/gui/book_export_coordinator.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/detail/call_on.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/footnote_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/preview_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/paragraph_style_menu.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/utils/chapter_cursor.h"
#include "kalahari/gui/utils/distraction_free_layout.h"
#include "kalahari/gui/utils/document_commands.h"
#include "kalahari/gui/widgets/standalone_info_bar.h"  // IWYU pragma: keep (StandaloneInfoBar converted to InfoBar in connect)
#include "kalahari/gui/widgets/status_bar_statistics.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// How long after the last move of the cursor the commands follow it, in milliseconds
constexpr int ACTION_STATE_DELAY_MS = 50;

/// A text of a volume of a series makes it the current volume of @p book
void followVolumeOf(core::ProjectManager& book, const QString& elementId) {
    if (const core::ProjectBook* volume = book.bookOf(elementId)) {
        book.setCurrentBook(volume->id);
    }
}

/// Whether the text at the cursor of @p text is as @p state says; false without a text
bool textIs(const editor::BookEditor* text, bool (editor::BookEditor::*state)() const) {
    return text != nullptr && (text->*state)();
}

/// The commands of the document in @p registry checked as the text at the cursor of @p text:
/// its format, its view mode, its alignment, its list and its style; none without a text
/// (the Dashboard, no tab)
void checkAsTextAtCursor(CommandRegistry& registry, const editor::BookEditor* text) {
    const auto setChecked = [&registry](const std::string& id, bool checked) {
        if (Command* command = registry.getCommand(id)) {
            command->isChecked = [checked]() { return checked; };
        }
    };

    setChecked("format.bold", textIs(text, &editor::BookEditor::isBold));
    setChecked("format.italic", textIs(text, &editor::BookEditor::isItalic));
    setChecked("format.underline", textIs(text, &editor::BookEditor::isUnderline));
    setChecked("format.strikethrough", textIs(text, &editor::BookEditor::isStrikethrough));
    setChecked("format.superscript", textIs(text, &editor::BookEditor::isSuperscript));
    setChecked("format.subscript", textIs(text, &editor::BookEditor::isSubscript));
    setChecked("format.smallCaps", textIs(text, &editor::BookEditor::isSmallCaps));
    setChecked("format.allCaps", textIs(text, &editor::BookEditor::isAllCaps));
    setChecked("table.headerRows", textIs(text, &editor::BookEditor::isTableHeader));

    const auto inMode = [text](editor::ViewMode mode) {
        return text != nullptr && text->viewMode() == mode;
    };
    setChecked("view.mode.continuous", inMode(editor::ViewMode::Continuous));
    setChecked("view.mode.page", inMode(editor::ViewMode::Page));

    const Qt::Alignment alignment = text != nullptr
                                        ? text->currentAlignment() & Qt::AlignHorizontal_Mask
                                        : Qt::Alignment();
    setChecked("format.alignLeft", text != nullptr && alignment == Qt::AlignLeft);
    setChecked("format.alignCenter", alignment == Qt::AlignHCenter);
    setChecked("format.alignRight", alignment == Qt::AlignRight);
    setChecked("format.justify", alignment == Qt::AlignJustify);

    // The kind of the list item at the cursor
    const std::optional<editor::ListKind> listKind =
        text != nullptr ? text->currentListKind() : std::nullopt;
    setChecked("format.bullets", listKind == editor::ListKind::Bulleted);
    setChecked("format.numbering", listKind == editor::ListKind::Numbered);

    // The style of the paragraph at the cursor; none on a line or a break
    const QString style = text != nullptr ? text->currentParagraphStyle() : QString();
    for (const StyleCommand& command : styleCommands()) {
        setChecked(command.commandId, !style.isEmpty() && style == QLatin1String(command.styleId));
    }
}

} // namespace

void MainWindow::createDocuments() {
    auto& logger = core::Logger::getInstance();

    // Create DocumentCoordinator after NavigatorCoordinator (needs it for dirty chapter tracking)
    // OpenSpec #00038 Phase 7 - Document operations extracted from MainWindow
    m_documentCoordinator = new DocumentCoordinator(
        *m_book, *m_commands, this, m_dockCoordinator->centralTabs(),
        m_dockCoordinator->navigatorPanel(), m_dockCoordinator->propertiesPanel(),
        m_dockCoordinator->dashboardPanel(), m_navigatorCoordinator,
        m_dockCoordinator->standaloneInfoBar(), statusBar(), [this]() { updateWindowTitle(); },
        [this]() {
            // An annotation or a note being written is kept before the documents are saved
            // or closed
            finishWriting();
            return hasUnsavedChanges();
        },
        this);
    // Connect DocumentCoordinator signals
    connect(m_documentCoordinator, &DocumentCoordinator::windowTitleChanged,
            this, &MainWindow::setWindowTitle);
    // Save, Save As and Save All are greyed out while they have nothing to save, and say why;
    // the tabs and the open book update them (updateEditorActionStates(),
    // updateBookCommands(), a closed tab). Their keys, and those of the commands of the open
    // book, say it in the status bar then.
    {
        CommandRegistry& registry = commands();
        utils::bindSaveCommands(
            registry,
            [this]() {
                return m_documentCoordinator != nullptr ? m_documentCoordinator->whyNotSave()
                                                        : QString();
            },
            [this]() {
                return m_documentCoordinator != nullptr ? m_documentCoordinator->whyNotSaveAs()
                                                        : QString();
            },
            [this]() {
                return m_documentCoordinator != nullptr ? m_documentCoordinator->whyNotSaveAll()
                                                        : QString();
            });
        utils::explainGreyedKeys(registry, this, statusBar());
    }
    // A file outside the book opened from the Navigator gets the keys, as a chapter does
    // (connected after the coordinator, which opens it); a new file, not saved yet, is
    // listed by its key
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::standaloneFileSelected, this,
            [this](const QString& path) {
                const EditorPanel* editor = getCurrentEditor();
                if (editor != nullptr
                    && (editor->property("standaloneFilePath").toString() == path
                        || editor->property("newFileKey").toString() == path)) {
                    focusCurrentText();
                }
            });
    // The gear of the bar at the bottom of the text: its colors in Settings > Editor > Colors
    connect(m_dockCoordinator->standaloneInfoBar(), &InfoBar::settingsClicked, this,
            settingsPageOpener(SettingsDialog::NOTICE_BAR_PAGE));

    // OpenSpec #00043: the commands follow the cursor once it stops, not at every move
    m_actionStateDebounceTimer = new QTimer(this);
    m_actionStateDebounceTimer->setSingleShot(true);
    m_actionStateDebounceTimer->setInterval(ACTION_STATE_DELAY_MS);
    connect(m_actionStateDebounceTimer, &QTimer::timeout,
            this, &MainWindow::updateEditorActionStates);

    logger.debug("MainWindow: DocumentCoordinator created");
}

void MainWindow::followBook() {
    auto& logger = core::Logger::getInstance();

    // The title of the window names the current volume of a series, with its number and the
    // name of the series as the project file has them
    connect(m_book.get(), &core::ProjectManager::currentBookChanged, this,
            &MainWindow::updateWindowTitle);
    connect(m_book.get(), &core::ProjectManager::projectChanged, this,
            &MainWindow::updateWindowTitle);

    // The books this window opens go to the top of the recent books
    core::RecentBooksManager::getInstance().follow(*m_book);

    // Connect ProjectManager signals (OpenSpec #00033 Phase D) to DocumentCoordinator
    auto& pm = book();
    connect(&pm, &core::ProjectManager::projectOpened,
            m_documentCoordinator, &DocumentCoordinator::onProjectOpened);
    connect(&pm, &core::ProjectManager::projectAboutToClose,
            m_documentCoordinator, &DocumentCoordinator::prepareForProjectClose);
    connect(&pm, &core::ProjectManager::projectClosed,
            m_documentCoordinator, &DocumentCoordinator::onProjectClosed);
    // The chapters still open when the book closes open there next time (its database is
    // still open then)
    connect(&pm, &core::ProjectManager::projectAboutToClose,
            this, &MainWindow::rememberChapterCursors);
    logger.debug("MainWindow: Connected ProjectManager signals to DocumentCoordinator");

    // The Book menu and the commands of the open book follow it
    connect(&pm, &core::ProjectManager::projectOpened, this, &MainWindow::updateBookCommands);
    connect(&pm, &core::ProjectManager::projectClosed, this, &MainWindow::updateBookCommands);
    updateBookCommands();
}

void MainWindow::setFileCallbacks(CommandCallbacks& callbacks) {
    // A document opened gets the keys
    callbacks.onNewDocument = [this]() {
        openGivingKeys(callOn(m_documentCoordinator, &DocumentCoordinator::onNewDocument));
    };
    callbacks.onNewProject = callOn(m_documentCoordinator, &DocumentCoordinator::onNewProject);
    callbacks.onOpenDocument = callOn(m_documentCoordinator, &DocumentCoordinator::onOpenDocument);
    callbacks.onOpenStandaloneFile = [this]() {
        openGivingKeys(callOn(m_documentCoordinator, &DocumentCoordinator::onOpenStandaloneFile));
    };
    // An annotation or a note being written is saved with the document
    const auto savingWriting = [this](void (DocumentCoordinator::*save)()) {
        return [this, save]() {
            finishWriting();
            if (m_documentCoordinator != nullptr) {
                (m_documentCoordinator->*save)();
            }
        };
    };
    callbacks.onSaveDocument = savingWriting(&DocumentCoordinator::onSaveDocument);
    callbacks.onSaveAsDocument = savingWriting(&DocumentCoordinator::onSaveAsDocument);
    callbacks.onSaveAll = savingWriting(&DocumentCoordinator::onSaveAll);
    callbacks.onCloseDocument =
        callOn(m_documentCoordinator, &DocumentCoordinator::onCloseDocument);
    callbacks.onImportArchive =
        callOn(m_documentCoordinator, &DocumentCoordinator::onImportArchive);
    callbacks.onExportArchive =
        callOn(m_documentCoordinator, &DocumentCoordinator::onExportArchive);
    callbacks.onExit = [this]() { onExit(); };
}

void MainWindow::openRecentBook(const QString& path) {
    if (m_documentCoordinator != nullptr) {
        m_documentCoordinator->onOpenRecentFile(path);
    }
}

void MainWindow::bindDocumentCommands() {
    CommandRegistry& registry = commands();
    // Find, the formats, the alignments, the view mode and the zoom work on the document in
    // front: without one (the Dashboard, no tab) they are greyed out with their keys, as in
    // Word without a document; over a chapter of a book open read-only, those that change it.
    // The tab in front updates them (updateEditorActionStates())
    utils::bindToDocument(
        registry, [this]() { return hasDocumentInFront(); },
        [this]() {
            const editor::BookEditor* text = textInFront();
            return text != nullptr && text->isReadOnly();
        });
    // Close Book and the export of the book's archive work on the open book: without one
    // they are greyed out, as the Book menu (updateBookCommands())
    utils::bindToOpenBook(registry, [this]() {
        return book().isProjectOpen();
    });
}

QWidget* MainWindow::pageInFront() {
    // The page the keys went to last, also in a window of its own
    if (m_documentWindows != nullptr) {
        return m_documentWindows->frontPage();
    }
    const QTabWidget* centralTabs =
        m_dockCoordinator != nullptr ? m_dockCoordinator->centralTabs() : nullptr;
    return centralTabs != nullptr ? centralTabs->currentWidget() : nullptr;
}

EditorPanel* MainWindow::getCurrentEditor() {
    return qobject_cast<EditorPanel*>(pageInFront());
}

PreviewPanel* MainWindow::currentPreview() {
    return qobject_cast<PreviewPanel*>(pageInFront());
}

editor::BookEditor* MainWindow::textInFront() {
    EditorPanel* editor = getCurrentEditor();
    return editor != nullptr ? editor->getBookEditor() : nullptr;
}

std::function<void()> MainWindow::onTextInFront(
    const std::function<void(editor::BookEditor&)>& change) {
    // The buttons checked as the text at the cursor is now
    return [this, change]() {
        if (editor::BookEditor* text = textInFront()) {
            change(*text);
        }
        updateEditorActionStates();
    };
}

std::function<void()> MainWindow::onPanelInFront(
    const std::function<void(EditorPanel&)>& action) {
    return [this, action]() {
        if (EditorPanel* editor = getCurrentEditor()) {
            action(*editor);
        }
        updateEditorActionStates();
    };
}

EditorPanel* MainWindow::panelOf(const editor::BookEditor& text) {
    for (QWidget* widget = text.parentWidget(); widget != nullptr;
         widget = widget->parentWidget()) {
        if (auto* panel = qobject_cast<EditorPanel*>(widget)) {
            return panel;
        }
    }
    return getCurrentEditor();
}

bool MainWindow::hasDocumentInFront() {
    return textInFront() != nullptr;
}

void MainWindow::showNotice(EditorPanel* editor, const QString& message,
                            const QString& actionText, const QString& actionToolTip,
                            std::function<void()> action) {
    m_documentCoordinator->showNotice(editor, message, actionText, actionToolTip,
                                      std::move(action));
}

void MainWindow::onFrontChanged(QWidget* page) {
    // The page, the zoom and the counts of the document in front in the status bar (none over
    // the Dashboard or without a tab)
    m_statusBarStatistics->setEditor(textInFront());
    // The zoom of the preview of a material follows it, and the page of a PDF file
    if (const PreviewPanel* preview = currentPreview()) {
        connect(preview, &PreviewPanel::zoomChanged, this, &MainWindow::updatePageStatus,
                Qt::UniqueConnection);
        connect(preview, &PreviewPanel::pageChanged, this, &MainWindow::updatePageStatus,
                Qt::UniqueConnection);
    }
    updatePageStatus();

    // Distraction-Free needs a document in front: it goes off over the Dashboard or
    // without a tab, and its command waits for a document
    if (isDistractionFree()
        && (getCurrentEditor() == nullptr || m_documentWindows->isDetached(page))) {
        m_distractionFreeLayout->setActive(false);
    }
    commands().updateActionState("view.mode.distraction-free");

    // The Navigator, the Properties panel, the Paragraph and Styles panel and the font boxes of
    // the toolbar follow the document in front; without one (the Dashboard, no tab) they are
    // empty, and the commands of the document greyed out
    NavigatorPanel* navigatorPanel = m_dockCoordinator->navigatorPanel();
    auto* editor = qobject_cast<EditorPanel*>(page);
    const QString elementId =
        editor != nullptr ? editor->property("elementId").toString() : QString();
    if (elementId.isEmpty()) {
        navigatorPanel->clearHighlight();
    } else {
        navigatorPanel->highlightElement(elementId);
        followVolumeOf(book(), elementId);
    }
    editor::BookEditor* text = editor != nullptr ? editor->getBookEditor() : nullptr;
    if (text != nullptr) {
        followEditor(*text);
    }
    if (PropertiesPanel* propertiesPanel = m_dockCoordinator->propertiesPanel()) {
        propertiesPanel->setActiveEditor(editor);
    }
    m_dockCoordinator->setParagraphEditor(text);
    if (m_toolbarManager) {
        m_toolbarManager->syncFontWidgetsToEditor(editor);
    }
    updateEditorActionStates();
}

void MainWindow::followEditor(editor::BookEditor& bookEditor) {
    // Disconnect any previous connections to avoid duplicates
    disconnect(&bookEditor, &editor::BookEditor::selectionChanged, this, nullptr);
    disconnect(&bookEditor, &editor::BookEditor::cursorPositionChanged, this, nullptr);
    disconnect(&bookEditor, &editor::BookEditor::viewModeChanged, this, nullptr);
    disconnect(&bookEditor, &editor::BookEditor::currentPageChanged, this, nullptr);
    disconnect(&bookEditor, &editor::BookEditor::totalPagesChanged, this, nullptr);
    disconnect(&bookEditor, &editor::BookEditor::zoomChanged, this, nullptr);
    disconnect(&bookEditor, &editor::BookEditor::contentChanged, this, nullptr);
    disconnect(&bookEditor, &editor::BookEditor::changeRefused, this, nullptr);
    disconnect(&bookEditor, &editor::BookEditor::searchColorsRequested, this, nullptr);

    // Connect to update action states when selection/cursor/viewMode changes
    connect(&bookEditor, &editor::BookEditor::selectionChanged,
            this, &MainWindow::updateEditorActionStates);
    // OpenSpec #00043: Use debounced updates for cursor changes
    connect(&bookEditor, &editor::BookEditor::cursorPositionChanged,
            this, [this](const editor::CursorPosition&) {
        if (m_actionStateDebounceTimer) {
            m_actionStateDebounceTimer->start();  // Restart timer on each move
        }
    });
    // Also a change with the cursor where it was, such as one made in the
    // Annotations panel: Undo is to be enabled for it
    connect(&bookEditor, &editor::BookEditor::contentChanged, this, [this]() {
        if (m_actionStateDebounceTimer) {
            m_actionStateDebounceTimer->start();
        }
    });
    connect(&bookEditor, &editor::BookEditor::viewModeChanged,
            this, [this](editor::ViewMode) {
        updateEditorActionStates();
        updatePageStatus();
    });

    // A key or a command that would change a chapter of a book open read-only:
    // the status bar says why nothing happened
    connect(&bookEditor, &editor::BookEditor::changeRefused, this,
            [this]() { showReadOnlyMessage(readOnlyReason()); });

    // The gear of the find bar: the colors of the hits
    connect(&bookEditor, &editor::BookEditor::searchColorsRequested, this,
            settingsPageOpener(SettingsDialog::EDITOR_COLORS_PAGE));

    // Page of the cursor and zoom in the status bar
    connect(&bookEditor, &editor::BookEditor::currentPageChanged,
            this, [this](int) { updatePageStatus(); });
    connect(&bookEditor, &editor::BookEditor::totalPagesChanged,
            this, [this](int) { updatePageStatus(); });
    connect(&bookEditor, &editor::BookEditor::zoomChanged,
            this, [this](double) { updatePageStatus(); });

    // Also an editor opened during Distraction-Free writing
    bookEditor.setDistractionFree(isDistractionFree());
}

void MainWindow::closeTab(QWidget* widget) {
    auto& logger = core::Logger::getInstance();
    if (widget == nullptr) {
        return;
    }
    auto* editor = qobject_cast<EditorPanel*>(widget);

    // An annotation or a note being written in this tab is kept first
    if (editor != nullptr && m_annotationsCoordinator != nullptr) {
        m_annotationsCoordinator->finishWriting(editor->getBookEditor());
    }
    if (editor != nullptr && m_footnoteCoordinator != nullptr) {
        m_footnoteCoordinator->finishWriting(editor->getBookEditor());
    }

    // Prompt to save if THIS tab has unsaved changes (Bug#2 fix).
    if (editor != nullptr && m_documentCoordinator != nullptr
        && m_documentCoordinator->isEditorDirty(editor)) {
        const auto reply = dialogs::MessageDialog::ask(
            this, tr("Unsaved Changes"),
            tr("This document has unsaved changes.\n\nDo you want to save before closing?"),
            tr("&Save"), tr("Do&n't Save"));

        if (reply == dialogs::MessageDialog::Answer::Cancel) {
            return;  // Do NOT close the tab.
        }

        if (reply == dialogs::MessageDialog::Answer::Accept) {
            // Close the tab only once its content is saved: a failed or cancelled
            // save keeps it open, with its changes
            if (!m_documentCoordinator->saveEditor(editor)) {
                return;
            }
        } else {  // Don't Save
            m_documentCoordinator->discardEditorChanges(editor);
        }
    }

    // A chapter opens next time where its cursor is now
    rememberChapterCursor(editor);

    // Remove tab and delete widget
    // (the keys go on to the page in front, not to the font box of the toolbar)
    DocumentWindows::removePage(widget);
    widget->deleteLater();
    // Save All saves the files of all tabs: the last file outside a book leaves it
    // nothing, also from a tab behind the one in front
    utils::updateSaveCommands(commands());

    logger.debug("Tab closed");
}

void MainWindow::updateEditorActionStates() {
    // Undo, Redo and the clipboard follow the element with the keys
    if (m_editCoordinator != nullptr) {
        m_editCoordinator->updateStates();
    }

    // The commands of the document follow the editor in front, checked as the text at the
    // cursor; without a document they are greyed out (utils::bindToDocument())
    const editor::BookEditor* bookEditor = textInFront();
    CommandRegistry& registry = commands();
    checkAsTextAtCursor(registry, bookEditor);

    utils::updateDocumentCommands(registry);
    // Save, Save As and Save All follow the tabs: a chapter, a file outside the book, none
    utils::updateSaveCommands(registry);
    // The export works on the book or on the text in front
    if (m_bookExportCoordinator != nullptr) {
        m_bookExportCoordinator->updateCommands();
    }

    // Sync the font family/size toolbar controls to the char format under the caret,
    // so they reflect the formatting at the cursor (updates on every cursor move /
    // selection change), not just the global default set on tab activation.
    if (bookEditor != nullptr && m_toolbarManager != nullptr) {
        m_toolbarManager->syncFontWidgetsToEditor(getCurrentEditor());
    }
}

void MainWindow::openGivingKeys(const std::function<void()>& open) {
    const DocumentWindows& texts = DocumentWindows::of(*m_dockCoordinator->centralTabs());
    const QWidget* front = texts.frontPage();
    const qsizetype count = texts.pages().size();
    open();
    // A tab more, or another one in front: a document was opened (also after the window that
    // chose it, as the window for choosing a file), or brought to the front in its window
    if (texts.frontPage() != front || texts.pages().size() != count) {
        focusCurrentText();
    }
}

void MainWindow::focusCurrentText() {
    // In the window behind a window of the program, the text gets the keys when it comes back
    if (editor::BookEditor* text = textInFront()) {
        text->setFocus(Qt::OtherFocusReason);
    }
}

void MainWindow::placeOpenedChapterCursor(const QString& elementId) {
    const auto opensAt = core::SettingsManager::getInstance().get<std::string>(
        utils::CHAPTER_OPENS_AT_KEY, utils::CHAPTER_OPENS_WHERE_LEFT);
    const core::ProjectDatabase* database = book().getDatabase();
    if (opensAt == utils::CHAPTER_OPENS_AT_START || database == nullptr || !database->isOpen()) {
        return;  // at its start, as a new editor has it
    }
    for (QWidget* page : DocumentWindows::of(*m_dockCoordinator->centralTabs()).pages()) {
        auto* editor = qobject_cast<EditorPanel*>(page);
        if (editor != nullptr && editor->getBookEditor() != nullptr
            && editor->property("elementId").toString() == elementId) {
            utils::restoreChapterCursor(*database, elementId, *editor->getBookEditor());
            return;
        }
    }
}

void MainWindow::rememberChapterCursor(const EditorPanel* editor) const {
    core::ProjectDatabase* database = book().getDatabase();
    if (editor == nullptr || editor->getBookEditor() == nullptr || database == nullptr
        || !database->isOpen()) {
        return;
    }
    // A chapter of the book, not a file outside it
    const QString elementId = editor->property("elementId").toString();
    if (!elementId.isEmpty()) {
        utils::rememberChapterCursor(*database, elementId, *editor->getBookEditor());
    }
}

void MainWindow::rememberChapterCursors() {
    core::ProjectDatabase* database = book().getDatabase();
    QTabWidget* centralTabs =
        m_dockCoordinator != nullptr ? m_dockCoordinator->centralTabs() : nullptr;
    if (database == nullptr || !database->isOpen() || centralTabs == nullptr) {
        return;
    }
    // One write to the book's database for all of them
    database->executeInTransaction([this, centralTabs]() {
        for (QWidget* page : DocumentWindows::of(*centralTabs).pages()) {
            rememberChapterCursor(qobject_cast<const EditorPanel*>(page));
        }
        return true;
    });
}

} // namespace kalahari::gui
