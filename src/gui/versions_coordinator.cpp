// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file versions_coordinator.cpp
/// @brief Save Version and Version History, and what the window of the versions chose

#include "kalahari/gui/versions_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/chapter_versions.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/clipboard_handler.h"
#include "kalahari/editor/editor_types.h"
#include "kalahari/gui/book_texts.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/version_history_dialog.h"
#include "kalahari/gui/dialogs/version_name_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/version_texts.h"

#include <QMimeData>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextDocument>

#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// How long the status bar says what was done with a version
constexpr int MESSAGE_MS = 8000;

/// The commands of the versions, in the File menu
constexpr const char* SAVE_COMMAND = "file.saveVersion";
constexpr const char* HISTORY_COMMAND = "file.versionHistory";

/// Place @p position of @p document as a paragraph and a character in it
editor::CursorPosition placeOf(const QTextDocument& document, int position) {
    const QTextBlock block = document.findBlock(position);
    return {block.blockNumber(), position - block.position()};
}

/// The words of the kind of element @p elementId ("chapter")
core::KindWords kindWordsOf(const core::ProjectManager& book, const QString& elementId) {
    const core::ProjectElement* element =
        book.findElement(elementId);
    return element != nullptr ? wordsOf(book, *element) : mainWords(book);
}

/// The title of element @p elementId
QString titleOf(const core::ProjectManager& book, const QString& elementId) {
    const core::ProjectElement* element =
        book.findElement(elementId);
    return element != nullptr ? element->title : QString();
}

}  // namespace

VersionsCoordinator::VersionsCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                         QTabWidget* centralTabs, ChapterOpener openChapter,
                                         NoticeShower showNotice, QStatusBar* statusBar,
                                         QWidget* window, QObject* parent)
    : QObject(parent),
      m_centralTabs(centralTabs),
      m_openChapter(std::move(openChapter)),
      m_showNotice(std::move(showNotice)),
      m_statusBar(statusBar),
      m_window(window),
      m_book(book),
      m_commands(commands) {
    // The commands follow the text in front and the open book
    connect(&DocumentWindows::of(*m_centralTabs), &DocumentWindows::frontChanged, this,
            &VersionsCoordinator::updateCommandStates);
    auto& projects = m_book;
    connect(&projects, &core::ProjectManager::projectOpened, this,
            &VersionsCoordinator::updateCommandStates);
    connect(&projects, &core::ProjectManager::projectClosed, this,
            &VersionsCoordinator::updateCommandStates);
    // And the setting that turns new versions off; the listener runs on the thread that
    // changes it, the commands change on the window's
    m_settingsListener =
        core::SettingsManager::getInstance().subscribe([this](const std::string& key) {
            if (key == core::ChapterVersions::ENABLED_SETTING) {
                QMetaObject::invokeMethod(this, "updateCommandStates", Qt::QueuedConnection);
            }
        });
}

VersionsCoordinator::~VersionsCoordinator() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
}

void VersionsCoordinator::connectCommands() {
    auto& registry = m_commands;
    const auto connectCommand = [&registry](const char* id, std::function<void()> execute,
                                            std::function<QString()> whyNot) {
        if (Command* command = registry.getCommand(id)) {
            command->execute = std::move(execute);
            command->isEnabled = [whyNot]() { return whyNot().isEmpty(); };
            command->disabledReason = std::move(whyNot);
            registry.updateActionState(id);
        }
    };
    connectCommand(
        SAVE_COMMAND, [this]() { saveVersion(); }, [this]() { return whyNotSave(); });
    connectCommand(
        HISTORY_COMMAND, [this]() { showHistory(); }, [this]() { return whyNotShowHistory(); });
}

QString VersionsCoordinator::whyNotSave() const {
    return whyNot(currentPanel(), true);
}

QString VersionsCoordinator::whyNotShowHistory() const {
    return whyNot(currentPanel(), false);
}

// =============================================================================
// Save Version
// =============================================================================

bool VersionsCoordinator::saveVersion(const QString& elementId, QWidget* parent) {
    EditorPanel* panel = panelFor(elementId);
    const QString reason = whyNot(panel, true);
    if (!reason.isEmpty()) {
        say(reason);
        return false;
    }
    return saveVersionOf(panel, parent != nullptr ? parent : m_window);
}

bool VersionsCoordinator::saveVersionOf(EditorPanel* panel, QWidget* parent) {
    const QString elementId = elementIdOf(panel);
    const core::KindWords kind = kindWordsOf(m_book, elementId);
    const QString title = titleOf(m_book, elementId);

    // The small window of its description, unless the writer wants none
    const bool ask = core::SettingsManager::getInstance().get<bool>(
        core::ChapterVersions::ASK_NAME_SETTING);
    QString name;
    if (ask) {
        dialogs::VersionNameDialog dialog(title, kind, parent);
        if (dialog.exec() != QDialog::Accepted) {
            return false;
        }
        name = dialog.name();
    }

    core::ChapterVersion version;
    const core::ProjectManager::VersionKept kept = m_book.keepVersion(
        elementId, panel->getBookEditor()->toKml(),
        {.origin = core::VersionOrigin::Manual, .name = name}, &version);
    if (kept != core::ProjectManager::VersionKept::Added) {
        //: In Polish: Nie zapisano wersji
        dialogs::MessageDialog::error(parent, tr("Version Not Saved"),
                                      //: In Polish: Nie można zapisać wersji na dysku.
                                      tr("The version cannot be written on the disk."));
        return false;
    }

    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), kind}};
    //: %1: the title of the text, %2: when the version was kept (today, 15:10). In Polish:
    //: Zapisano wersję {kind:genitive} „%1” (%2).
    QString message = core::fillWords(tr("Saved a version of the {kind} \"%1\" (%2)."), nouns)
                          .arg(title, versionTime(version.created));
    if (!ask) {
        //: After "Saved a version...", when no window asked for its description. In Polish:
        //: Opis można dodać w historii wersji (F2).
        message += QLatin1Char(' ') + tr("The description can be added in the version history "
                                         "(F2).");
    }
    say(message);
    return true;
}

// =============================================================================
// Version History
// =============================================================================

bool VersionsCoordinator::showHistory(const QString& elementId) {
    EditorPanel* panel = panelFor(elementId);
    const QString reason = whyNot(panel, false);
    if (!reason.isEmpty()) {
        say(reason);
        return false;
    }

    auto& pm = m_book;
    const QString id = elementIdOf(panel);
    editor::BookEditor* editor = panel->getBookEditor();
    dialogs::VersionHistoryDialog::Text text;
    text.elementId = id;
    text.title = titleOf(m_book, id);
    // The title of its volume of a series
    const core::ProjectBook* volume = volumeOfText(m_book, id);
    text.bookTitle = volume != nullptr ? volume->title : QString();
    text.kind = kindWordsOf(m_book, id);
    text.kml = editor->toKml();
    text.editor = editor;
    text.readOnly = pm.isReadOnly();
    text.whyNotSave = whyNot(panel, true);

    // Saved from the window, a version is the text in its editor, as Save Version keeps it
    dialogs::VersionHistoryDialog dialog(m_book, m_commands,
        text,
        [this, id](QWidget* parent) {
            if (EditorPanel* open = openPanel(id)) {
                saveVersionOf(open, parent);
            }
        },
        m_window);
    dialog.exec();

    // The text may have been closed meanwhile: what was chosen goes to it only when it is open
    EditorPanel* open = openPanel(id);
    if (open == nullptr) {
        return true;
    }
    switch (dialog.choice()) {
    case dialogs::VersionHistoryDialog::Choice::Restore:
        restoreVersion(open, dialog.chosenVersion(), dialog.chosenKml());
        break;
    case dialogs::VersionHistoryDialog::Choice::Insert:
        insertFragment(open, dialog.chosenVersion(), dialog.chosenKml());
        break;
    case dialogs::VersionHistoryDialog::Choice::None:
        break;
    }
    return true;
}

bool VersionsCoordinator::restoreVersion(EditorPanel* editor, const core::ChapterVersion& version,
                                         const QString& kml) {
    editor::BookEditor* text = editor != nullptr ? editor->getBookEditor() : nullptr;
    auto& pm = m_book;
    if (text == nullptr || text->isReadOnly() || pm.isReadOnly()) {
        return false;
    }
    const QString elementId = elementIdOf(editor);

    // Nothing is lost: the text as it is now is kept first
    const core::ProjectManager::VersionKept kept =
        pm.keepVersion(elementId, text->toKml(),
                       {.origin = core::VersionOrigin::Restore, .restored = version.created});
    if (kept == core::ProjectManager::VersionKept::Failed) {
        //: In Polish: Nie przywrócono wersji
        dialogs::MessageDialog::error(m_window, tr("Version Not Restored"),
                                      //: In Polish: Nie można zapisać bieżącego tekstu jako
                                      //: wersji, więc wersja nie została przywrócona.
                                      tr("The current text cannot be kept as a version, so "
                                         "the version is not restored."));
        return false;
    }

    text->replaceWithKml(kml);
    text->ensureCursorVisible();
    text->setFocus();
    core::Logger::getInstance().info("VersionsCoordinator: Version {} of {} restored",
                                     version.file.toStdString(), elementId.toStdString());

    // The bar under the text says so, with Undo, until the text changes
    const QString when = versionTime(version.created);
    QString message;
    if (kept == core::ProjectManager::VersionKept::NoText) {
        //: %1: when the version was kept (today, 14:52); the text before it was empty. In
        //: Polish: Przywrócono wersję z %1. Ctrl+Z cofa przywrócenie.
        message = tr("Restored the version of %1. Ctrl+Z undoes the restoring.").arg(when);
    } else {
        //: %1: when the version was kept (today, 14:52). In Polish: Przywrócono wersję z %1.
        //: Tekst sprzed przywrócenia jest zapisany jako wersja, a Ctrl+Z cofa przywrócenie.
        message = tr("Restored the version of %1. The text from before the restoring is kept "
                     "as a version, and Ctrl+Z undoes the restoring.")
                      .arg(when);
    }
    if (m_showNotice) {
        m_showNotice(editor, message,
                     //: The button of the bar after a version was restored. In Polish: Cofn&ij
                     tr("&Undo"),
                     //: In Polish: Cofnij przywrócenie, jak Ctrl+Z
                     tr("Undo the restoring, as Ctrl+Z does"), [this, elementId]() {
                         if (EditorPanel* open = openPanel(elementId)) {
                             open->getBookEditor()->undo();
                             open->getBookEditor()->setFocus();
                         }
                     });
    } else {
        say(message);
    }
    return true;
}

bool VersionsCoordinator::insertFragment(EditorPanel* editor, const core::ChapterVersion& version,
                                         const QString& fragment) {
    editor::BookEditor* text = editor != nullptr ? editor->getBookEditor() : nullptr;
    if (text == nullptr || text->isReadOnly() || fragment.isEmpty()) {
        return false;
    }
    const QTextCursor before = text->selectionCursor();
    if (before.isNull()) {
        return false;
    }
    const int start = before.selectionStart();
    const std::unique_ptr<QMimeData> data = editor::ClipboardHandler::mimeDataOf(fragment);
    text->insertFromMimeData(data.get());

    // The fragment inserted, selected: the cursor is at its end
    if (const QTextDocument* document = text->textDocument()) {
        text->setSelection({placeOf(*document, start), text->cursorPosition()});
    }
    text->ensureCursorVisible();
    text->setFocus();
    //: %1: when the version was kept (today, 14:52). In Polish: Wstawiono fragment wersji z %1.
    //: Ctrl+Z cofa wstawienie.
    say(tr("Inserted a fragment of the version of %1. Ctrl+Z undoes the inserting.")
            .arg(versionTime(version.created)));
    return true;
}

// =============================================================================
// The texts
// =============================================================================

EditorPanel* VersionsCoordinator::currentPanel() const {
    auto* panel = qobject_cast<EditorPanel*>(DocumentWindows::of(*m_centralTabs).frontPage());
    return panel != nullptr && panel->getBookEditor() != nullptr ? panel : nullptr;
}

EditorPanel* VersionsCoordinator::openPanel(const QString& elementId) const {
    if (elementId.isEmpty()) {
        return currentPanel();
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* panel = qobject_cast<EditorPanel*>(page);
        if (panel != nullptr && panel->getBookEditor() != nullptr &&
            elementIdOf(panel) == elementId) {
            return panel;
        }
    }
    return nullptr;
}

EditorPanel* VersionsCoordinator::panelFor(const QString& elementId) {
    if (EditorPanel* panel = openPanel(elementId)) {
        DocumentWindows::of(*m_centralTabs).showPage(panel);
        return panel;
    }
    if (elementId.isEmpty() || !m_openChapter) {
        return nullptr;
    }
    m_openChapter(elementId);
    return openPanel(elementId);
}

QString VersionsCoordinator::elementIdOf(const EditorPanel* panel) {
    return panel != nullptr ? panel->property("elementId").toString() : QString();
}

QString VersionsCoordinator::whyNot(const EditorPanel* panel, bool saving) const {
    auto& pm = m_book;
    // With where to turn them on, whatever is in front
    if (saving && !versionsEnabled()) {
        return versionsOffReason();
    }
    if (panel == nullptr) {
        //: Why Save Version and Version History are greyed out. In Polish: Na wierzchu nie ma
        //: tekstu książki
        return tr("No text of the book is in front");
    }
    const QString elementId = elementIdOf(panel);
    if (elementId.isEmpty() || !pm.isProjectOpen()) {
        if (!panel->property("isStandaloneFile").toBool()) {
            return tr("No text of the book is in front");
        }
        return pm.isProjectOpen()
                   //: In Polish: Wersje mają tylko teksty książki, a ten plik nie należy do
                   //: otwartej książki
                   ? tr("Only the texts of a book have versions, and this file is not part of "
                        "the open book")
                   //: In Polish: Wersje mają tylko teksty książki, a ten plik nie należy do
                   //: żadnej książki
                   : tr("Only the texts of a book have versions, and this file is not part of "
                        "a book");
    }
    if (!pm.versionsOf(elementId)) {
        //: In Polish: Ten tekst nie ma pliku w folderze książki, więc nie ma wersji
        return tr("This text has no file in the folder of the book, so it has no versions");
    }
    if (saving && pm.isReadOnly()) {
        return readOnlyReason();
    }
    return QString();
}

void VersionsCoordinator::say(const QString& message) const {
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(message, MESSAGE_MS);
    }
}

void VersionsCoordinator::updateCommandStates() const {
    auto& registry = m_commands;
    registry.updateActionState(SAVE_COMMAND);
    registry.updateActionState(HISTORY_COMMAND);
}

}  // namespace kalahari::gui
