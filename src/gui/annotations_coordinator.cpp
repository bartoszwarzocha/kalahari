// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotations_coordinator.cpp
/// @brief The writer's annotations: the commands for them, the documents they are in, the
///        Annotations panel and the cards under the paragraphs (the frame their text is
///        written in: annotations_coordinator_frame.cpp)

#include "kalahari/gui/annotations_coordinator.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/chapter_document.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/standalone_file.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/kml_document_model.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/annotation_entry.h"
#include "kalahari/gui/panels/annotation_frame.h"
#include "kalahari/gui/panels/annotations_panel.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/settings_dialog.h"

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QEvent>
#include <QFileInfo>
#include <QMenu>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextDocument>
#include <QTimer>

#include <algorithm>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// @brief How long after the last edit of the text the panel lists the annotations (ms)
constexpr int REFRESH_DELAY_MS = 300;

/// @brief How long the message that there is no further to-do stays (ms)
constexpr int MESSAGE_TIMEOUT_MS = 3000;

/// @brief The commands of the annotations, whose state follows the document in front
const char* const COMMANDS[] = {"insert.annotation",           "insert.comment",
                                "insert.todo",                 "insert.note",
                                "edit.nextTodo",               "edit.previousTodo",
                                "view.collapseAllAnnotations", "view.expandAllAnnotations"};

/// @brief The annotations of an editor's document, in text order
editor::AnnotationList annotationsOf(const editor::BookEditor& editor) {
    editor::AnnotationList annotations;
    for (const editor::AnnotationPlace& place : editor.annotations()) {
        annotations.append(place.annotation);
    }
    return annotations;
}

/// @brief A to-do not done yet
bool isOpenTodo(const editor::Annotation& annotation) {
    return annotation.kind == editor::AnnotationKind::Todo && !annotation.done;
}

/// @brief A cursor over a range of a document: it follows the edits of the text
QTextCursor rangeCursor(QTextDocument* document, int start, int end) {
    QTextCursor cursor(document);
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    return cursor;
}

}  // namespace

AnnotationsCoordinator::AnnotationsCoordinator(core::ProjectManager& book,
                                               CommandRegistry& commands, const WindowParts& parts,
                                               ChapterOpener openChapter, QObject* parent)
    : QObject(parent),
      m_panel(parts.panel),
      m_dock(parts.dock),
      m_centralTabs(parts.centralTabs),
      m_openChapter(std::move(openChapter)),
      m_statusBar(parts.statusBar),
      m_book(book),
      m_commands(commands) {
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(REFRESH_DELAY_MS);
    connect(m_refreshTimer, &QTimer::timeout, this, &AnnotationsCoordinator::refresh);

    connect(&DocumentWindows::of(*m_centralTabs), &DocumentWindows::frontChanged, this,
            &AnnotationsCoordinator::onCurrentTabChanged);

    // Another book: other chapters, other files
    auto& projects = m_book;
    const auto bookChanged = [this]() {
        m_fileCache.clear();
        updateCommandStates();
        scheduleRefresh();
    };
    connect(&projects, &core::ProjectManager::projectOpened, this, bookChanged);
    connect(&projects, &core::ProjectManager::projectClosed, this, bookChanged);

    connect(m_panel, &AnnotationsPanel::annotationActivated, this,
            &AnnotationsCoordinator::onAnnotationActivated);
    connect(m_panel, &AnnotationsPanel::editRequested, this,
            &AnnotationsCoordinator::onEditRequested);
    connect(m_panel, &AnnotationsPanel::doneToggled, this, &AnnotationsCoordinator::onDoneToggled);
    connect(m_panel, &AnnotationsPanel::deleteRequested, this,
            &AnnotationsCoordinator::onDeleteRequested);
    connect(m_panel, &AnnotationsPanel::editorFocusRequested, this,
            &AnnotationsCoordinator::onEditorFocusRequested);
    connect(m_panel, &AnnotationsPanel::scopeChanged, this, &AnnotationsCoordinator::refresh);

    // The list is made while the panel can be seen; one made old meanwhile is made again
    // when it comes into view
    if (m_dock != nullptr) {
        connect(m_dock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
            if (visible && m_stale) {
                refresh();
            }
        });
    }

    onCurrentTabChanged();
}

AnnotationsCoordinator::~AnnotationsCoordinator() {
    disconnect(&m_book, nullptr, this, nullptr);
    if (m_frame != nullptr) {
        m_frame->disconnect(this);  // the frame goes with its editor
    }
}

void AnnotationsCoordinator::connectCommands() {
    auto& registry = m_commands;
    const auto connectCommand = [&registry](const std::string& id, std::function<void()> execute,
                                            std::function<bool()> enabled,
                                            std::function<QString()> whyNot = {}) {
        if (Command* command = registry.getCommand(id)) {
            command->execute = std::move(execute);
            command->isEnabled = std::move(enabled);
            command->disabledReason = std::move(whyNot);
            registry.updateActionState(id);
        }
    };

    const auto hasDocument = [this]() { return currentEditor() != nullptr; };
    // A plain text file keeps no annotations: none is added to it; nor to a chapter of a book
    // open read-only, whose commands say why
    const auto canAnnotate = [this]() {
        const editor::BookEditor* editor = currentEditor();
        return editor != nullptr && editor->annotationsAllowed() && !editor->isReadOnly();
    };
    const auto whyNot = [this]() {
        const editor::BookEditor* editor = currentEditor();
        return editor != nullptr && editor->isReadOnly() ? readOnlyReason() : QString();
    };
    connectCommand("insert.annotation", [this]() { showAddMenu(); }, canAnnotate, whyNot);
    connectCommand(
        "insert.comment", [this]() { addAnnotation(editor::AnnotationKind::Comment); }, canAnnotate,
        whyNot);
    connectCommand(
        "insert.todo", [this]() { addAnnotation(editor::AnnotationKind::Todo); }, canAnnotate,
        whyNot);
    connectCommand(
        "insert.note", [this]() { addAnnotation(editor::AnnotationKind::Note); }, canAnnotate,
        whyNot);
    connectCommand("edit.nextTodo", [this]() { goToNextTodo(); }, hasDocument);
    connectCommand("edit.previousTodo", [this]() { goToPreviousTodo(); }, hasDocument);

    // The cards under the paragraphs of the document in front, while it shows them
    const auto showsCards = [this]() {
        const editor::BookEditor* editor = currentEditor();
        return editor != nullptr && editor->showsAnnotationCards();
    };
    const auto whyNoCards = [this]() {
        return currentEditor() != nullptr
                   ? tr("Only with the annotation cards under the paragraphs (View menu), in "
                        "the continuous view")
                   : QString();
    };
    const auto collapseAll = [this](bool collapsed) {
        if (editor::BookEditor* editor = currentEditor()) {
            editor->setAllAnnotationsCollapsed(collapsed);
        }
    };
    connectCommand(
        "view.collapseAllAnnotations", [collapseAll]() { collapseAll(true); }, showsCards,
        whyNoCards);
    connectCommand(
        "view.expandAllAnnotations", [collapseAll]() { collapseAll(false); }, showsCards,
        whyNoCards);

    // F9 goes to the panel and back; Annotations in the menu shows or hides the panel
    m_panelAction = registry.getAction(QStringLiteral("view.annotations"));
    if (m_panelAction != nullptr) {
        m_panelAction->installEventFilter(this);
    }

    m_panel->setTodoActions(registry.getAction(QStringLiteral("edit.previousTodo")),
                            registry.getAction(QStringLiteral("edit.nextTodo")));
    onCurrentTabChanged();  // the context menu of the document in front
}

QString AnnotationsCoordinator::author() {
    const std::string setting = core::SettingsManager::getInstance().get<std::string>(
        "annotations.author", std::string());
    return QString::fromStdString(setting).trimmed();
}

bool AnnotationsCoordinator::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_panelAction && event->type() == QEvent::Shortcut) {
        togglePanelFocus();
        return true;
    }

    // The file of a document, set when it opens or saved under another name: a plain text
    // file keeps no annotations
    if (event->type() == QEvent::DynamicPropertyChange &&
        static_cast<QDynamicPropertyChangeEvent*>(event)->propertyName() ==
            "standaloneFilePath") {
        auto* panel = qobject_cast<EditorPanel*>(watched);
        if (followFileType(panel) && panel == currentEditorPanel()) {
            updateCommandStates();
            scheduleRefresh();
        }
    }
    return QObject::eventFilter(watched, event);
}

// =============================================================================
// Commands
// =============================================================================

bool AnnotationsCoordinator::addAnnotation(editor::AnnotationKind kind) {
    EditorPanel* panel = currentEditorPanel();
    editor::BookEditor* editor = panel != nullptr ? panel->getBookEditor() : nullptr;
    if (editor == nullptr || !editor->annotationsAllowed() || editor->isReadOnly()) {
        return false;
    }
    finishWriting();  // the text of the open frame is kept
    const QTextCursor selection = editor->selectionCursor();
    if (selection.isNull()) {
        return false;
    }

    Writing writing;
    writing.editor = editor;
    writing.elementId = elementIdOf(panel);
    writing.kind = kind;
    writing.author = author();
    writing.range =
        rangeCursor(selection.document(), selection.selectionStart(), selection.selectionEnd());
    openFrame(writing, QString());
    return true;
}

void AnnotationsCoordinator::showAddMenu() {
    editor::BookEditor* editor = currentEditor();
    if (editor == nullptr) {
        return;
    }

    QMenu menu(editor);
    fillAddMenu(&menu);

    // Under the cursor
    const QRect cursor = editor->inputMethodQuery(Qt::ImCursorRectangle).toRect();
    const QAction* chosen = menu.exec(editor->mapToGlobal(cursor.bottomLeft()));
    if (chosen != nullptr) {
        addAnnotation(static_cast<editor::AnnotationKind>(chosen->data().toInt()));
    }
}

void AnnotationsCoordinator::fillAddMenu(QMenu* menu) {
    // Each with its access key, unique in the menu (test_menu_access_keys)
    auto& art = core::ArtProvider::getInstance();
    const auto add = [menu, &art](const char* icon, const QString& text,
                                  editor::AnnotationKind kind) {
        menu->addAction(art.getIcon(QString::fromLatin1(icon)), text)
            ->setData(static_cast<int>(kind));
    };
    add("insert.comment", tr("&Comment"), editor::AnnotationKind::Comment);
    add("insert.todo", tr("&To do"), editor::AnnotationKind::Todo);
    add("insert.note", tr("&Note"), editor::AnnotationKind::Note);
}

bool AnnotationsCoordinator::editAnnotation(const QString& elementId, const QString& annotationId,
                                            bool fromPanel) {
    finishWriting();  // the text of the open frame is kept

    // An annotation of a chapter not in front is edited after its chapter is brought to the
    // front (opened when it is not), so the chapter's undo history has the change
    const editor::BookEditor* inFront = currentEditor();
    editor::BookEditor* editor = editorFor(elementId);
    const std::optional<editor::AnnotationPlace> place =
        editor != nullptr ? placeOf(*editor, annotationId) : std::nullopt;
    if (!place) {
        return false;
    }
    // An annotation of a book open read-only is only read: the text shows its place, and the
    // panel its card
    if (editor->isReadOnly()) {
        editor->goToAnnotation(annotationId);
        if (m_dock != nullptr && !m_dock->isVisible()) {
            m_dock->show();
        }
        m_panel->revealAnnotation(annotationKey(elementId, annotationId));
        return false;
    }
    if (fromPanel) {
        editor->goToAnnotation(annotationId);  // the text shows its place
    }

    Writing writing;
    writing.editor = editor;
    writing.elementId = elementId;
    writing.annotationId = annotationId;
    writing.kind = place->annotation.kind;
    writing.author = place->annotation.author;
    writing.range = rangeCursor(editor->textDocument(), place->start, place->end);
    writing.fromPanel = fromPanel;
    openFrame(writing, place->annotation.text);

    // Bringing the chapter to the front may take the keys from the frame: they go back
    if (editor != inFront) {
        AnnotationFrame* frame = m_frame;
        QTimer::singleShot(0, frame, [frame]() {
            const QWidget* focus = QApplication::focusWidget();
            if (focus == nullptr || !frame->isAncestorOf(focus)) {
                frame->startTyping();
            }
        });
    }
    return true;
}

bool AnnotationsCoordinator::goToNextTodo() {
    return goToTodo(true);
}

bool AnnotationsCoordinator::goToPreviousTodo() {
    return goToTodo(false);
}

bool AnnotationsCoordinator::goToTodo(bool next) {
    EditorPanel* panel = currentEditorPanel();
    editor::BookEditor* editor = panel != nullptr ? panel->getBookEditor() : nullptr;
    if (editor == nullptr) {
        return false;
    }

    const QString id = next ? editor->goToNextTodo() : editor->goToPreviousTodo();
    if (!id.isEmpty()) {
        m_panel->selectAnnotation(annotationKey(elementIdOf(panel), id));
        return true;
    }
    if (m_panel->scope() == AnnotationScope::Book && goToTodoInOtherChapter(next)) {
        return true;
    }

    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(next ? tr("No to-do after the cursor")
                                      : tr("No to-do before the cursor"),
                                 MESSAGE_TIMEOUT_MS);
    }
    return false;
}

bool AnnotationsCoordinator::goToTodoInOtherChapter(bool next) {
    const QString currentId = elementIdOf(currentEditorPanel());
    if (currentId.isEmpty() || !m_book.isProjectOpen()) {
        return false;  // a document outside the book
    }
    const std::vector<ChapterAnnotations> chapters = bookAnnotations();
    const auto current =
        std::find_if(chapters.cbegin(), chapters.cend(),
                     [&currentId](const ChapterAnnotations& c) { return c.elementId == currentId; });
    if (current == chapters.cend()) {
        return false;
    }

    // The first to-do of a chapter after it, or the last one of a chapter before it
    if (next) {
        for (auto chapter = std::next(current); chapter != chapters.cend(); ++chapter) {
            const auto todo = std::find_if(chapter->annotations.cbegin(),
                                           chapter->annotations.cend(), isOpenTodo);
            if (todo != chapter->annotations.cend()) {
                return goToAnnotation(chapter->elementId, todo->id);
            }
        }
        return false;
    }
    for (auto chapter = std::make_reverse_iterator(current); chapter != chapters.crend(); ++chapter) {
        const auto todo = std::find_if(chapter->annotations.crbegin(),
                                       chapter->annotations.crend(), isOpenTodo);
        if (todo != chapter->annotations.crend()) {
            return goToAnnotation(chapter->elementId, todo->id);
        }
    }
    return false;
}

bool AnnotationsCoordinator::goToAnnotation(const QString& elementId,
                                            const QString& annotationId) {
    editor::BookEditor* editor = editorFor(elementId);
    if (editor == nullptr || !editor->goToAnnotation(annotationId)) {
        return false;
    }
    m_panel->selectAnnotation(annotationKey(elementId, annotationId));
    return true;
}

void AnnotationsCoordinator::togglePanelFocus() {
    if (m_dock == nullptr) {
        return;
    }

    // From the panel: it goes, and the keys go back to the text
    if (m_panel->hasFocusInside()) {
        m_dock->hide();
        if (editor::BookEditor* editor = currentEditor()) {
            editor->setFocus(Qt::ShortcutFocusReason);
        }
        return;
    }

    // To the panel, with the card of the annotation at the cursor
    m_dock->show();
    m_dock->raise();
    if (m_stale) {
        refresh();
    }
    m_panel->focusList(keyAtCursor());
}

void AnnotationsCoordinator::refresh() {
    m_refreshTimer->stop();

    auto& projects = m_book;
    const bool bookOpen = projects.isProjectOpen();
    EditorPanel* current = currentEditorPanel();
    const editor::BookEditor* editor = current != nullptr ? current->getBookEditor() : nullptr;
    m_panel->setAnnotationsAllowed(editor == nullptr || editor->annotationsAllowed());
    m_panel->setBookScopeAvailable(bookOpen);
    m_panel->setDocumentAvailable(editor != nullptr);
    // The annotations of a book open read-only are only read: those of the book, or of its
    // chapter in front
    m_panel->setReadOnly(m_panel->scope() == AnnotationScope::Book && bookOpen
                             ? projects.isReadOnly()
                             : editor != nullptr && editor->isReadOnly());

    // The names of what the panel lists: the kind of the element in front ("Story"), and the
    // main texts the writer opens in the book
    std::optional<core::KindWords> inFront;
    if (const core::ProjectElement* element =
            bookOpen ? projects.findElement(elementIdOf(current)) : nullptr) {
        inFront = wordsOf(m_book, *element);
    }
    std::optional<core::KindWords> bookTexts;
    if (const core::KindRef mainKind = projects.mainTextKind()) {
        bookTexts = wordsOf(mainKind);
    }
    m_panel->setKindNames(inFront, bookTexts, bookOpen);
    m_stale = false;
    showEntries(current, editor, bookOpen);
}

void AnnotationsCoordinator::showEntries(const EditorPanel* current,
                                         const editor::BookEditor* editor, bool bookOpen) {
    std::vector<AnnotationEntry> entries;
    const auto addEntries = [&entries](const QString& elementId, const QString& title,
                                       int chapterOrder, const editor::AnnotationList& list) {
        int textOrder = 0;
        for (const editor::Annotation& annotation : list) {
            entries.push_back({.annotation = annotation,
                               .elementId = elementId,
                               .chapterTitle = title,
                               .chapterOrder = chapterOrder,
                               .textOrder = textOrder++});
        }
    };
    if (m_panel->scope() == AnnotationScope::Book && bookOpen) {
        int chapterOrder = 0;
        for (const ChapterAnnotations& chapter : bookAnnotations()) {
            addEntries(chapter.elementId, chapter.title, chapterOrder++, chapter.annotations);
        }
    } else if (editor != nullptr) {
        addEntries(elementIdOf(current), DocumentWindows::pageTitle(m_book, current), 0,
                   annotationsOf(*editor));
    }
    m_panel->setEntries(entries);
}

// =============================================================================
// Documents
// =============================================================================

EditorPanel* AnnotationsCoordinator::currentEditorPanel() const {
    return qobject_cast<EditorPanel*>(DocumentWindows::of(*m_centralTabs).frontPage());
}

editor::BookEditor* AnnotationsCoordinator::currentEditor() const {
    EditorPanel* panel = currentEditorPanel();
    return panel != nullptr ? panel->getBookEditor() : nullptr;
}

bool AnnotationsCoordinator::followFileType(EditorPanel* panel) {
    editor::BookEditor* editor = panel != nullptr ? panel->getBookEditor() : nullptr;
    if (editor == nullptr) {
        return false;
    }
    // A chapter of the book has no file of its own, and a new file not saved yet no path
    const QString path = panel->property("standaloneFilePath").toString();
    const bool allowed = path.isEmpty() || core::StandaloneFile::typeOf(path) !=
                                               core::StandaloneFile::Type::PlainText;
    if (allowed == editor->annotationsAllowed()) {
        return false;
    }
    editor->setAnnotationsAllowed(allowed);
    return true;
}

QString AnnotationsCoordinator::elementIdOf(const EditorPanel* panel) const {
    return panel != nullptr ? panel->property("elementId").toString() : QString();
}

EditorPanel* AnnotationsCoordinator::openPanel(const QString& elementId) const {
    if (elementId.isEmpty()) {
        return currentEditorPanel();
    }
    return DocumentWindows::of(*m_centralTabs).pageOf<EditorPanel>(elementId);
}

std::optional<editor::AnnotationPlace> AnnotationsCoordinator::placeOf(
    const editor::BookEditor& editor, const QString& annotationId) {
    const QTextDocument* document = editor.textDocument();
    if (document == nullptr) {
        return std::nullopt;
    }
    return editor::findAnnotation(*document, annotationId);
}

editor::BookEditor* AnnotationsCoordinator::openEditor(const QString& elementId) const {
    EditorPanel* panel = openPanel(elementId);
    return panel != nullptr ? panel->getBookEditor() : nullptr;
}

editor::BookEditor* AnnotationsCoordinator::editorFor(const QString& elementId) {
    if (EditorPanel* panel = openPanel(elementId)) {
        // Its tab in front: what is done there is seen, and Ctrl+Z undoes it there
        DocumentWindows::of(*m_centralTabs).showPage(panel);
        return panel->getBookEditor();
    }
    if (elementId.isEmpty() || !m_openChapter) {
        return nullptr;
    }
    m_openChapter(elementId);
    return openEditor(elementId);
}

std::vector<AnnotationsCoordinator::ChapterAnnotations> AnnotationsCoordinator::bookAnnotations() {
    std::vector<ChapterAnnotations> chapters;
    auto& projects = m_book;
    const core::BookProject* project = projects.project();
    if (project == nullptr) {
        return chapters;
    }

    // The text elements of the book, in reading order
    for (const core::ProjectElement* element : project->readingOrder()) {
        if (core::ProjectManager::formOf(*element) == core::ElementForm::Text) {
            chapters.push_back({.elementId = element->id,
                                .title = element->title,
                                .annotations = chapterAnnotations(element->id)});
        }
    }
    return chapters;
}

editor::AnnotationList AnnotationsCoordinator::chapterAnnotations(const QString& elementId) {
    if (const editor::BookEditor* editor = openEditor(elementId)) {
        return annotationsOf(*editor);  // with the changes not saved yet
    }
    return fileAnnotations(elementId);
}

editor::AnnotationList AnnotationsCoordinator::fileAnnotations(const QString& elementId) {
    auto& projects = m_book;
    const core::ProjectElement* element = projects.findElement(elementId);
    if (element == nullptr || core::ProjectManager::formOf(*element) != core::ElementForm::Text) {
        return {};
    }
    const QString filePath = projects.filePathOf(*element);
    const QFileInfo info(filePath);
    if (filePath.isEmpty() || !info.exists()) {
        return {};
    }

    // Read again only when the file changed
    const QDateTime modified = info.lastModified();
    const auto cached = m_fileCache.constFind(filePath);
    if (cached != m_fileCache.cend() && cached->modified == modified) {
        return cached->annotations;
    }
    editor::AnnotationList annotations;
    if (const std::optional<core::ChapterDocument> chapter = core::ChapterDocument::load(filePath)) {
        annotations = editor::KmlDocumentModel::readAnnotations(chapter->kml());
    }
    m_fileCache.insert(filePath, CachedFile{.modified = modified, .annotations = annotations});
    return annotations;
}

QString AnnotationsCoordinator::keyAtCursor() const {
    EditorPanel* panel = currentEditorPanel();
    const editor::BookEditor* editor = panel != nullptr ? panel->getBookEditor() : nullptr;
    if (editor == nullptr) {
        return {};
    }
    const int position = editor->selectionCursor().selectionStart();
    const std::vector<editor::AnnotationPlace> places = editor->annotations();  // by their ends

    // The one the cursor is in or on, else the last one before it, else the first one after
    const editor::AnnotationPlace* found = nullptr;
    for (const editor::AnnotationPlace& place : places) {
        if (place.start <= position && position <= place.end) {
            found = &place;
            break;
        }
        if (place.end <= position) {
            found = &place;
        }
    }
    if (found == nullptr && !places.empty()) {
        found = &places.front();
    }
    return found != nullptr ? annotationKey(elementIdOf(panel), found->annotation.id) : QString();
}

// =============================================================================
// The panel
// =============================================================================

void AnnotationsCoordinator::onCurrentTabChanged() {
    if (editor::BookEditor* editor = currentEditor()) {
        // Its file may be set later, or be saved as another type (eventFilter())
        EditorPanel* panel = currentEditorPanel();
        panel->installEventFilter(this);
        followFileType(panel);

        auto& registry = m_commands;
        editor->setContextMenuActions({registry.getAction(QStringLiteral("insert.comment")),
                                       registry.getAction(QStringLiteral("insert.todo")),
                                       registry.getAction(QStringLiteral("insert.note"))});
        connect(editor, &editor::BookEditor::contentChanged, this,
                &AnnotationsCoordinator::onEditorContentChanged, Qt::UniqueConnection);
        connect(editor, &editor::BookEditor::annotationMarkClicked, this,
                &AnnotationsCoordinator::onMarkClicked, Qt::UniqueConnection);
        // Edit Annotation in the text's menu, and a double click on a card, as a click on a
        // mark without the cards
        connect(editor, &editor::BookEditor::annotationEditRequested, this,
                &AnnotationsCoordinator::onMarkClicked, Qt::UniqueConnection);
        connect(editor, &editor::BookEditor::annotationCardClicked, this,
                &AnnotationsCoordinator::onCardClicked, Qt::UniqueConnection);
        connect(editor, &editor::BookEditor::annotationCardTextPressed, this,
                &AnnotationsCoordinator::onCardTextPressed, Qt::UniqueConnection);
        connect(editor, &editor::BookEditor::annotationCardSettingsRequested, this,
                &AnnotationsCoordinator::onCardSettingsRequested, Qt::UniqueConnection);
        connect(editor, &editor::BookEditor::annotationCardsShownChanged, this,
                &AnnotationsCoordinator::updateCommandStates, Qt::UniqueConnection);
    }
    updateCommandStates();
    if (m_panel->isVisible()) {
        refresh();
    } else {
        m_stale = true;
    }
}

void AnnotationsCoordinator::onEditorContentChanged() {
    // An annotation edited in the frame and taken off the text meanwhile (Ctrl+Z): nothing
    // to write its text to
    if (m_writing && m_writing->editor == sender() && !m_writing->annotationId.isEmpty() &&
        !placeOf(*m_writing->editor, m_writing->annotationId)) {
        cancelWriting();
    }
    scheduleRefresh();
}

void AnnotationsCoordinator::scheduleRefresh() {
    if (m_panel->isVisible()) {
        m_refreshTimer->start();
    } else {
        m_stale = true;
    }
}

void AnnotationsCoordinator::updateCommandStates() {
    auto& registry = m_commands;
    for (const char* id : COMMANDS) {
        registry.updateActionState(id);
    }
}

void AnnotationsCoordinator::onAnnotationActivated(const AnnotationEntry& entry) {
    goToAnnotation(entry.elementId, entry.annotation.id);
}

void AnnotationsCoordinator::onEditRequested(const AnnotationEntry& entry) {
    editAnnotation(entry.elementId, entry.annotation.id, true);
}

void AnnotationsCoordinator::onDoneToggled(const AnnotationEntry& entry, bool done) {
    editor::BookEditor* editor = editorFor(entry.elementId);
    const std::optional<editor::AnnotationPlace> place =
        editor != nullptr ? placeOf(*editor, entry.annotation.id) : std::nullopt;
    if (place && place->annotation.done != done) {
        editor::Annotation changed = place->annotation;
        changed.done = done;
        editor->updateAnnotation(changed);  // a step of its own
    }
    refresh();  // the card shows the annotation as it is now
}

void AnnotationsCoordinator::onDeleteRequested(const AnnotationEntry& entry) {
    // Its frame has nothing to write to any more
    if (m_writing && m_writing->annotationId == entry.annotation.id &&
        m_writing->elementId == entry.elementId) {
        cancelWriting();
    }
    if (editor::BookEditor* editor = editorFor(entry.elementId)) {
        editor->removeAnnotation(entry.annotation.id);
    }
    refresh();
}

void AnnotationsCoordinator::onEditorFocusRequested() {
    if (editor::BookEditor* editor = currentEditor()) {
        editor->setFocus(Qt::OtherFocusReason);
    }
}

// =============================================================================
// The cards under the paragraphs
// =============================================================================

void AnnotationsCoordinator::onCardClicked(const QString& annotationId) {
    // The editor went to the annotation: the panel shows its card too
    if (sender() == currentEditor()) {
        m_panel->selectAnnotation(annotationKey(elementIdOf(currentEditorPanel()), annotationId));
    }
}

void AnnotationsCoordinator::onCardSettingsRequested() {
    emit settingsPageRequested(QString::fromLatin1(SettingsDialog::ANNOTATIONS_PAGE));
}

void AnnotationsCoordinator::onCardTextPressed(const QString& annotationId,
                                               const QPointF& inText) {
    // Written on its card at once, from where it was clicked (user's test of 16.11)
    if (sender() == currentEditor() &&
        editAnnotation(elementIdOf(currentEditorPanel()), annotationId, false) &&
        m_frame != nullptr) {
        m_frame->startTypingAt(inText);
    }
}

}  // namespace kalahari::gui
