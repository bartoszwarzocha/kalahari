// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_deleting.cpp
/// @brief NavigatorCoordinator: an element deleted from the book – its texts saved first, its
///        tabs closed, its files kept, moved to the system's Trash or deleted for good

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_dictionary.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/element_tree.h"
#include "kalahari/core/file_trash.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/detail/navigator_coordinator_internal.h"
#include "kalahari/gui/dialogs/delete_dialogs.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/panels/publishing_card_panel.h"

#include <QDialog>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLatin1Char>
#include <QList>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <optional>
#include <ranges>
#include <utility>

namespace kalahari::gui {

namespace {

/// The name of card @p cardId in the book's dictionary; an empty one when it has none
core::DictionaryName dictionaryNameOf(const core::ProjectManager& book, const QString& cardId) {
    const core::DictionaryName* name = book.bookDictionary().findNameOfCard(cardId);
    return name != nullptr ? *name : core::DictionaryName{};
}

/// The name @p nameId of a deleted card goes from the book's dictionary, unless the writer
/// keeps it there (@p keep)
void forgetName(core::ProjectManager& book, const QString& nameId, bool keep) {
    if (keep || nameId.isEmpty()) {
        return;
    }
    if (!book.changeBookDictionary(
            [&nameId](core::BookDictionary& dictionary) { dictionary.removeName(nameId); })) {
        core::Logger::getInstance().warn("NavigatorCoordinator: The name of a deleted card "
                                         "stays in the book's dictionary");
    }
}

/// @p paths one a line, with the separators of the system; several paths are indented, as a
/// list
QString pathLines(const QStringList& paths) {
    QStringList native;
    for (const QString& path : paths) {
        native << QDir::toNativeSeparators(path);
    }
    return navigator::listLines(native);
}

/// What the window of Delete from Book lists for @p element, with its card's name
/// @p dictionaryName in the book's dictionary, and where its files can go: they stay in the
/// book's folder, or go to the system's Trash, or for good from a folder without one
dialogs::DeleteFromBookDialog::Content deleteContentOf(const core::ProjectManager& book,
                                                       const core::ProjectElement& element,
                                                       const QString& dictionaryName) {
    QStringList files = book.filesOf(element);
    const bool trash = !files.isEmpty() && std::ranges::all_of(files, [](const QString& file) {
        return core::canMoveToTrash(file);
    });
    const bool unassigned = std::ranges::all_of(
        files, [&book](const QString& file) { return book.listsAsUnassigned(file); });
    return {.element = element,
            .files = std::move(files),
            .projectFolder = book.getProjectPath(),
            .trash = trash,
            .unassigned = unassigned,
            .dictionaryName = dictionaryName};
}

/// Whether to delete an element from the book although the changes of its texts @p unsaved,
/// it or elements inside it, could not be saved to their files
bool deleteAnyway(QWidget* window, const core::ProjectManager& book,
                  const QList<const core::ProjectElement*>& unsaved) {
    QString question;
    if (unsaved.size() == 1) {
        const QHash<QString, core::KindWords> nouns{
            {QStringLiteral("kind"), wordsOf(book, *unsaved.first())}};
        //: In Polish: Zmian w {kind:locative} „%1” nie udało się zapisać w pliku.
        //: Mimo to usunąć {kind:m=go|f=ją|n=je|p=je} z książki? Plik zachowa tekst
        //: zapisany wcześniej.
        question = core::fillWords(NavigatorCoordinator::tr(
                                       "The changes in the {kind} \"%1\" could not be saved "
                                       "to its file.\n\nDelete {kind:s=it|p=them} from the "
                                       "book anyway? The file keeps the text saved before."),
                                   nouns)
                       .arg(unsaved.first()->title);
    } else {
        QStringList titles;
        for (const core::ProjectElement* each : unsaved) {
            titles << each->title;
        }
        question = NavigatorCoordinator::tr(
                       "The changes in these elements could not be saved to their files:\n%1\n\n"
                       "Delete them from the book anyway? Their files keep the text saved "
                       "before.")
                       .arg(navigator::listLines(titles));
    }
    return dialogs::MessageDialog::confirm(
        window, NavigatorCoordinator::tr("Delete from Book"), question,
        NavigatorCoordinator::tr("Delete &Anyway"), dialogs::MessageDialog::Kind::Warning,
        dialogs::MessageDialog::DefaultButton::Cancel);
}

/// The files deleted, as they went, and those that could not be deleted
struct DeletedFiles {
    QStringList trashed;  ///< Gone to the system's Trash
    QStringList forGood;  ///< Deleted for good
    QStringList failed;   ///< Still on the disk

    /// Delete @p files for good
    void removeForGood(const QStringList& files) {
        for (const QString& file : files) {
            if (QFile::remove(file)) {
                forGood << file;
            } else {
                failed << file;
            }
        }
    }
};

/// Whether the files @p refused, which the Trash did not take, go for good
bool deleteForGood(QWidget* window, const QStringList& refused) {
    const bool one = refused.size() == 1;
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("bin"), dialogs::trashWords()}};
    const QString question =
        core::fillWords(one ? NavigatorCoordinator::tr(
                                  "The {bin} did not take the file:\n%1\n\nDelete it for good? "
                                  "It cannot be restored then.")
                            : NavigatorCoordinator::tr(
                                  "The {bin} did not take these files:\n%1\n\nDelete them for "
                                  "good? They cannot be restored then."),
                        nouns)
            .arg(pathLines(refused));
    dialogs::MessageDialog dialog(
        dialogs::MessageDialog::Kind::Warning,
        one ? NavigatorCoordinator::tr("Delete File") : NavigatorCoordinator::tr("Delete Files"),
        question, window);
    dialog.setQuestionButtons(NavigatorCoordinator::tr("Delete for &Good"),
                              one ? NavigatorCoordinator::tr("&Keep the File")
                                  : NavigatorCoordinator::tr("&Keep the Files"));
    dialog.setDefaultButton(dialogs::MessageDialog::DefaultButton::Cancel);
    dialog.exec();
    return dialog.answer() == dialogs::MessageDialog::Answer::Accept;
}

/// The writer is told that the files @p failed could not be deleted
void sayNotDeleted(QWidget* window, const QStringList& failed) {
    const bool one = failed.size() == 1;
    dialogs::MessageDialog::error(
        window,
        one ? NavigatorCoordinator::tr("Delete File") : NavigatorCoordinator::tr("Delete Files"),
        (one ? NavigatorCoordinator::tr("The file could not be deleted:\n%1")
             : NavigatorCoordinator::tr("These files could not be deleted:\n%1"))
            .arg(pathLines(failed)));
}

}  // namespace

void NavigatorCoordinator::onRequestDelete(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Delete requested but no project open");
        return;
    }

    const core::ProjectElement* found = pm.findElement(elementId);
    if (found == nullptr) {
        logger.warn("NavigatorCoordinator: Element not found for delete: {}",
                    elementId.toStdString());
        dialogs::MessageDialog::warning(window, tr("Delete Failed"),
                                        tr("Could not find the element to delete."));
        return;
    }
    // A copy: deleting it changes the project
    const core::ProjectElement element = *found;

    // The window lists what goes from the book and says where the files go; a card's name in
    // the book's dictionary goes with it, unless the writer keeps it there
    const core::DictionaryName cardName = dictionaryNameOf(pm, elementId);
    const dialogs::DeleteFromBookDialog::Content content =
        deleteContentOf(pm, element, cardName.text());
    dialogs::DeleteFromBookDialog dialog(content, core::ProjectManager::installedBookTypes(),
                                         window);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const bool withFiles = dialog.deleteFiles();

    // The files that stay, or go to the Trash, keep the changes of the open tabs
    if (!withFiles || content.trash) {
        const QList<const core::ProjectElement*> unsaved = saveTextsOf(element);
        if (!unsaved.isEmpty() && !deleteAnyway(window, pm, unsaved)) {
            return;
        }
    }

    // ProjectManager takes the element, with the elements inside it, out of the project and
    // saves it at once
    const std::optional<core::ProjectElement> removed = pm.removeElement(elementId);
    if (!removed) {
        logger.error("NavigatorCoordinator: Failed to save the project after delete");
        dialogs::MessageDialog::warning(window, tr("Delete Failed"),
                                        tr("Failed to save changes."));
        return;
    }
    logger.info("NavigatorCoordinator: Deleted element: {}", elementId.toStdString());
    forgetName(pm, cardName.id, dialog.keepName());
    closeTabsOf(*removed);

    // The files go to the Trash, or for good from a folder without one; those that stay are
    // under "Unassigned Files"
    if (withFiles) {
        deleteFiles(content.files, content.trash);
    }
    refreshNavigator();
    m_propertiesPanel->refresh();  // a deleted element leaves the panel to the book

    const QHash<QString, core::KindWords> nouns{
        {QStringLiteral("kind"), wordsOf(m_book, element)}};
    //: In Polish: Usunięto {kind:accusative} z książki: %1
    m_statusBar->showMessage(
        core::fillWords(tr("{Kind} deleted from the book: %1"), nouns).arg(element.title),
        STATUS_MESSAGE_MS);
    emit documentModified();
}

QList<const core::ProjectElement*> NavigatorCoordinator::saveTextsOf(
    const core::ProjectElement& element) {
    QList<const core::ProjectElement*> elements{&element};
    elements << core::allElementsIn(element.elements);
    QList<const core::ProjectElement*> unsaved;
    for (const core::ProjectElement* each : std::as_const(elements)) {
        // A text with a file gets the changes of its open tab; a part or a window element has
        // no text
        if (core::ProjectManager::formOf(*each) == core::ElementForm::Text &&
            !each->file.isEmpty() && !saveText(*each)) {
            unsaved.append(each);
        }
    }
    return unsaved;
}

bool NavigatorCoordinator::saveText(const core::ProjectElement& text) {
    auto& pm = m_book;
    auto* editor = DocumentWindows::of(*m_centralTabs).pageOf<EditorPanel>(text.id);
    const bool changed = editor != nullptr && editor->isModified();  // than the saved text
    if (changed) {
        pm.setChapterContent(text.id, editor->getContent());
    }
    // Also a text not open, changed and not saved yet (Replace All in Book)
    const bool toSave = changed || pm.hasUnsavedText(text.id);
    if (!pm.saveChapterContent(text.id)) {
        return false;
    }
    if (toSave) {
        // Saved: the tab and the Navigator no longer show changes
        m_dirtyChapters[text.id] = false;
        emit chapterDirtyStateChanged(text.id, false);
    }
    if (changed) {
        editor->setUnmodified();
        if (const QString tabText = DocumentWindows::tabText(editor);
            tabText.startsWith(QLatin1Char('*'))) {
            DocumentWindows::setTabText(editor, tabText.mid(1));
        }
    }
    // The file goes back to the book with its title, status and notes: a book made before
    // Kalahari wrote them to the files has others there
    if (!pm.saveChapterDetails(text.id)) {
        core::Logger::getInstance().warn("NavigatorCoordinator: The file of '{}' keeps the "
                                         "title, the status and the notes it had",
                                         text.title.toStdString());
    }
    return true;
}

void NavigatorCoordinator::closeTabsOf(const core::ProjectElement& element) {
    QStringList ids{element.id};
    for (const core::ProjectElement* inner : core::allElementsIn(element.elements)) {
        ids << inner->id;
    }
    const QList<QWidget*> pages = DocumentWindows::of(*m_centralTabs).pages();
    for (QWidget* page : pages | std::views::reverse) {
        if (!ids.contains(page->property("elementId").toString())) {
            continue;
        }
        if (qobject_cast<PublishingCardPanel*>(page) != nullptr) {
            // The card For Publishers stays: it shows another version of the part
            page->setProperty("elementId", QString());
        } else {
            DocumentWindows::removePage(page);
            page->deleteLater();
        }
    }

    // Their unsaved changes went with them
    for (const QString& id : std::as_const(ids)) {
        if (m_dirtyChapters.take(id)) {
            emit chapterDirtyStateChanged(id, false);
        }
    }
    if (ids.contains(m_currentElementId)) {
        m_currentElementId.clear();
    }
}

QStringList NavigatorCoordinator::deleteFiles(const QStringList& files, bool trash,
                                              bool* forGood) {
    auto& logger = core::Logger::getInstance();
    auto* window = qobject_cast<QWidget*>(parent());
    DeletedFiles deleted;
    QStringList refused;  // What the Trash did not take
    if (trash) {
        for (const QString& file : files) {
            if (core::moveToTrash(file)) {
                deleted.trashed << file;
            } else {
                refused << file;
            }
        }
    } else {
        deleted.removeForGood(files);
    }

    // What the Trash did not take goes for good only when the writer says so
    QStringList kept;
    if (!refused.isEmpty() && deleteForGood(window, refused)) {
        deleted.removeForGood(refused);
    } else {
        kept << refused;
    }

    // The versions of the texts go as their files went; those of a file that stays stay
    const QStringList versionsStay = m_book.deleteVersionsOf(deleted.trashed, true) +
                                     m_book.deleteVersionsOf(deleted.forGood, false);
    if (!versionsStay.isEmpty()) {
        logger.warn("NavigatorCoordinator: The versions of {} deleted file(s) stay",
                    versionsStay.size());
    }

    if (!deleted.failed.isEmpty()) {
        logger.error("NavigatorCoordinator: Could not delete {} file(s)", deleted.failed.size());
        sayNotDeleted(window, deleted.failed);
        kept << deleted.failed;
    }
    if (forGood != nullptr) {
        *forGood = !deleted.forGood.isEmpty();
    }
    logger.info("NavigatorCoordinator: Deleted {} of {} file(s){}", files.size() - kept.size(),
                files.size(), trash ? " to the Trash" : "");
    return kept;
}

QString navigator::listLines(const QStringList& lines) {
    if (lines.size() == 1) {
        return lines.first();
    }
    QStringList indented;
    for (const QString& line : lines) {
        indented << QStringLiteral("  ") + line;
    }
    return indented.join(QLatin1Char('\n'));
}

} // namespace kalahari::gui
