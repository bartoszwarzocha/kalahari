// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_adding.cpp
/// @brief NavigatorCoordinator: the elements added – in the window of a new element (Add
///        Element, New File), a card by its name, a new chapter, a new spread – and shown where
///        they went

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/spread.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_types.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/card_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"

#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QHash>
#include <QImage>
#include <QStatusBar>
#include <QString>
#include <QTabWidget>
#include <QWidget>

#include <functional>
#include <optional>

namespace kalahari::gui {

namespace {

/// The new material that the window of a new element chose: a copy of a file, a picture saved
/// in the Workshop's folder, a web address or none of them; of the cover, at the place of its
/// part on the cover (@p coverParts)
core::NewMaterial newMaterialOf(const dialogs::NewFileDialog& dialog,
                                const core::CoverParts& coverParts) {
    core::NewMaterial material;
    material.title = dialog.title();
    if (const QImage picture = dialog.materialPicture(); !picture.isNull()) {
        material.data = IncomingMaterials::pngOf(picture);
        material.fileName = IncomingMaterials::pictureFileName(QDateTime::currentDateTime());
    } else {
        material.filePath = dialog.materialFile();
    }
    material.url = dialog.materialAddress().toString();
    material.links = dialog.materialLinks();
    if (const QString part = dialog.coverPart(); !part.isEmpty()) {
        material.cover.part = part;
        material.cover.place = core::CoverMaterial::defaultPlaceOf(part, coverParts);
    }
    return material;
}

}  // namespace

void NavigatorCoordinator::onRequestAdd(const AddTarget& target) {
    addWithWindow(target);
}

void NavigatorCoordinator::onRequestAddHere() {
    onRequestAdd(addTargetHere());
}

bool NavigatorCoordinator::onRequestAddCard(const QString& title, const core::KindRef& kind) {
    AddTarget target;
    target.scope = AddTarget::Scope::Workshop;
    target.kind = kind;
    target.byName = true;
    return addWithWindow(target, {}, title);
}

bool NavigatorCoordinator::addWithWindow(
    const AddTarget& target, const std::function<void(dialogs::NewFileDialog&)>& prepare,
    const QString& title) {
    auto& logger = core::Logger::getInstance();
    if (!m_book.canChange()) {
        logger.warn("NavigatorCoordinator: Add requested but no book can be changed");
        return false;
    }

    // The window starts at the place it was opened on; without a choice at its top it offers
    // the kinds of that place only
    const dialogs::NewFileDialog::Book book =
        dialogs::NewFileDialog::forAdding(m_book, target, NavigatorPanel::addChooser());
    if (book.kinds.isEmpty()) {
        logger.warn("NavigatorCoordinator: Nothing can be added there");
        return false;
    }

    // A card chosen by its name needs no window: it is added at once, with the name given or
    // the proposed one ("Character 3"), and its form opens with the name selected
    if (book.byName && book.kinds.at(book.current).kind.kind->isCard()) {
        return addCardByName(book.kinds.at(book.current), title);
    }

    dialogs::NewFileDialog dialog(book, core::ProjectManager::installedBookTypes(),
                                  qobject_cast<QWidget*>(parent()));
    if (!title.isEmpty()) {
        dialog.setTitle(title);
    }
    if (prepare) {
        prepare(dialog);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    return addChosen(dialog);
}

bool NavigatorCoordinator::addCardByName(const dialogs::NewFileKind& entry,
                                         const QString& title) {
    const QString name = title.simplified().isEmpty() ? entry.title : title.simplified();
    const QString elementId = m_book.addElement(entry.kind, name, entry.place.place,
                                                entry.place.groupId, entry.place.index);
    if (!showAddedOrWhy(elementId, entry.kind, name)) {
        return false;
    }
    emit documentModified();
    return true;
}

bool NavigatorCoordinator::addChosen(const dialogs::NewFileDialog& dialog) {
    const core::KindRef kind = dialog.kind();
    const QString chosenTitle = dialog.title();
    // A material is a copy of a file in the Workshop's folder, a picture saved there, a web
    // address or none of them; any other element gets its chapter file, and ProjectManager
    // saves the project at once
    const bool material = kind && kind.kind->isMaterial();
    const QString elementId =
        material ? m_book.addMaterial(newMaterialOf(dialog, m_book.coverParts()), kind)
                 : addTextChosen(dialog, kind, chosenTitle);
    const QString why =
        material && elementId.isEmpty() ? whyMaterialFailed(dialog) : QString();
    if (!showAddedOrWhy(elementId, kind, chosenTitle, why)) {
        return false;
    }
    if (material) {
        // What the writer asked the program to download comes after; the card of the new
        // material opens in the middle of the window, ready for its description
        if (dialog.downloadChosen()) {
            download(elementId, MaterialDownloader::policy() == MaterialDownloader::Policy::Ask);
        }
        onRequestOpenMaterialCard(elementId, true);
    }
    emit documentModified();
    return true;
}

QString NavigatorCoordinator::addTextChosen(const dialogs::NewFileDialog& dialog,
                                            const core::KindRef& kind, const QString& title) {
    // A text for publishers of its part, with its template
    if (const QString part = dialog.publishingPart(); !part.isEmpty()) {
        return m_book.addPublishingText(part, dialog.publishingTemplate(), title);
    }
    const core::ElementPlace at = dialog.place();
    return m_book.addElement(kind, title, at.place, at.groupId, at.index,
                             {.takeInside = dialog.takeInside(), .status = dialog.status()});
}

QString NavigatorCoordinator::whyMaterialFailed(const dialogs::NewFileDialog& dialog) {
    if (const QString file = dialog.materialFile(); !file.isEmpty()) {
        //: %1: the file the writer chose. In Polish: Nie udało się dodać kopii pliku do
        //: książki:\n%1\nSzczegóły są w dzienniku programu.
        return tr("The copy of the file could not be added to the book:\n%1\nThe program's "
                  "log has the details.")
            .arg(QDir::toNativeSeparators(file));
    }
    if (!dialog.materialPicture().isNull()) {
        //: In Polish: Nie udało się zapisać obrazu w książce. Szczegóły są w dzienniku
        //: programu.
        return tr("The picture could not be saved in the book. The program's log has the "
                  "details.");
    }
    return {};
}

bool NavigatorCoordinator::showAddedOrWhy(const QString& elementId, const core::KindRef& kind,
                                          const QString& title, const QString& why) {
    auto& logger = core::Logger::getInstance();
    // The messages name the kind added: "Working note added", "Could not add a story"
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(kind)}};
    if (elementId.isEmpty()) {
        logger.error("NavigatorCoordinator: Failed to add '{}'", title.toStdString());
        //: In Polish: Nie udało się dodać {kind:genitive}
        const QString heading = core::fillWords(tr("Add {Kind} Failed"), nouns);
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), heading,
                                        why.isEmpty() ? tr("Failed to save changes.") : why);
        return false;
    }
    logger.info("NavigatorCoordinator: Added '{}' (id={})", title.toStdString(),
                elementId.toStdString());
    showAdded(elementId, title);
    //: In Polish: Dodano {kind:accusative}: %1
    m_statusBar->showMessage(core::fillWords(tr("{Kind} added: %1"), nouns).arg(title),
                             STATUS_MESSAGE_MS);
    return true;
}

void NavigatorCoordinator::showAdded(const QString& elementId, const QString& title) {
    // The new element is shown, also inside a collapsed part
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element != nullptr &&
        core::ProjectManager::formOf(*element) == core::ElementForm::Window &&
        !core::ProjectManager::isMaterial(*element)) {
        onElementSelected(elementId, title);  // a mind map, a timeline: on its tab
        return;
    }
    if (element == nullptr || core::ProjectManager::formOf(*element) != core::ElementForm::Text) {
        return;
    }

    // A text opens in the editor, ready for writing at its start; a card on its form, with
    // the name selected, so that typing replaces the proposed one ("Character 3")
    onElementSelected(elementId, title);
    if (auto* card = qobject_cast<CardPanel*>(m_centralTabs->currentWidget());
        card != nullptr && card->elementId() == elementId) {
        card->page()->focusName();
        return;
    }
    if (EditorPanel* editor = getCurrentEditor();
        editor != nullptr && editor->property("elementId").toString() == elementId) {
        editor->getBookEditor()->setCursorPosition(editor::CursorPosition{});
        editor->getBookEditor()->setFocus(Qt::OtherFocusReason);
    }
}

void NavigatorCoordinator::onRequestNewChapter() {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    if (project == nullptr) {
        core::Logger::getInstance().warn(
            "NavigatorCoordinator: New chapter requested but no project open");
        return;
    }

    // Right after the element in front when its list can have a chapter there (in a part, the
    // kind of a chapter in it); else in the whole book, at the end of the main section
    AddTarget target = addTargetHere();
    const std::optional<core::ElementPlace> at =
        target.scope == AddTarget::Scope::Element ? project->placeOf(target.id) : std::nullopt;
    const core::KindRef chapter =
        at && at->place == core::BookPlace::Main ? pm.chapterKindFor(at->place, at->groupId)
                                                 : core::KindRef{};
    if (chapter && pm.newPlaceAfter(target.id, chapter)) {
        target.kind = chapter;
    } else {
        target = AddTarget{};
        target.kind = pm.chapterKindFor(core::BookPlace::Main);
    }
    // A chapter by its name: the small window of its title
    target.byName = true;
    onRequestAdd(target);
}

AddTarget NavigatorCoordinator::addTargetHere() const {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    AddTarget target;  // The whole book
    const EditorPanel* editor = getCurrentEditor();
    if (project == nullptr || editor == nullptr) {
        return target;
    }
    const QString elementId = editor->property("elementId").toString();
    const core::ProjectElement* element = pm.findElement(elementId);
    const std::optional<core::ElementPlace> at = project->placeOf(elementId);
    if (element == nullptr || !at) {
        return target;  // A file of the book outside its text, or a file outside the book
    }

    // An element of the Workshop: the group of its kind; one of the book: right after it
    if (at->place == core::BookPlace::Workshop) {
        target.scope = AddTarget::Scope::Workshop;
        if (const core::KindRef kind = core::ProjectManager::kindOf(*element)) {
            target.kinds.append(kind);
            target.kind = kind;
        }
    } else {
        target.scope = AddTarget::Scope::Element;
        target.id = elementId;
    }
    return target;
}

void NavigatorCoordinator::onRequestNewSpread() {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    const core::KindRef spread = core::ProjectManager::installedBookTypes().findKind(
        QString::fromLatin1(core::ProjectManager::BASE_PACKAGE),
        QString::fromLatin1(core::SpreadData::KIND));
    if ((project == nullptr) || !spread) {
        core::Logger::getInstance().warn(
            "NavigatorCoordinator: New spread requested but no project open or no kind of it");
        return;
    }

    // Right after the element in front (a text, a spread on its card), else the one chosen in
    // the Navigator, when its list can have a spread there; else at the end of the main part
    AddTarget target = addTargetHere();
    if (target.scope != AddTarget::Scope::Element) {
        if (const QString chosen = chosenBookElement(*project); !chosen.isEmpty()) {
            target = AddTarget{};
            target.scope = AddTarget::Scope::Element;
            target.id = chosen;
        }
    }
    if (target.scope != AddTarget::Scope::Element || !pm.newPlaceAfter(target.id, spread)) {
        target = AddTarget{};
        target.scope = AddTarget::Scope::Section;
        target.place = core::BookPlace::Main;
    }
    target.kind = spread;
    // By its name: the small window of its title
    target.byName = true;
    onRequestAdd(target);
}

QString NavigatorCoordinator::chosenBookElement(const core::BookProject& project) const {
    if (m_centralTabs == nullptr) {
        return {};
    }
    const QWidget* front = DocumentWindows::of(*m_centralTabs).frontPage();
    QString chosen = front != nullptr ? front->property("elementId").toString() : QString();
    if (chosen.isEmpty() && m_navigatorPanel != nullptr) {
        chosen = m_navigatorPanel->currentElementId();
    }
    if (chosen.isEmpty()) {
        return {};
    }
    const std::optional<core::ElementPlace> at = project.placeOf(chosen);
    return at && at->place != core::BookPlace::Workshop ? chosen : QString();
}

NavigatorCoordinator::NewFile NavigatorCoordinator::onRequestNewFile(const QString& untitled) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: New file requested but no project open");
        return {};
    }

    // The writer chooses the kind, the title and the place, or an empty text file
    dialogs::NewFileDialog dialog(dialogs::NewFileDialog::openBook(m_book, untitled),
                                  core::ProjectManager::installedBookTypes(), window);
    if (dialog.exec() != QDialog::Accepted) {
        return {};
    }
    const QString title = dialog.title();
    if (dialog.outsideBook()) {
        return {.made = NewFile::Made::OutsideFile, .title = title};
    }

    // An empty text file of the book is no element of its text: it goes to "Other Files"
    if (dialog.emptyFileInBook()) {
        const QString fileId = pm.addBookFile(title);
        if (fileId.isEmpty()) {
            logger.error("NavigatorCoordinator: Failed to add the file '{}'", title.toStdString());
            //: In Polish: Nie udało się dodać pliku
            dialogs::MessageDialog::warning(window, tr("Add File Failed"),
                                            tr("Failed to save changes."));
            return {};
        }
        logger.info("NavigatorCoordinator: New file of the book '{}' (id={})",
                    title.toStdString(), fileId.toStdString());
        refreshNavigator();
        m_navigatorPanel->revealElement(fileId);
        onElementSelected(fileId, title);
        //: An empty text file added to the files of the book outside its text. In Polish:
        //: Dodano plik do grupy „Inne pliki”: %1
        m_statusBar->showMessage(tr("File added to Other Files: %1").arg(title),
                                 STATUS_MESSAGE_MS);
        emit documentModified();
        return {.made = NewFile::Made::BookFile, .title = title};
    }

    // ProjectManager makes the chapter file of the element and saves the project at once; the
    // new element is shown, also inside a collapsed part, and opens in the editor
    const core::KindRef kind = dialog.kind();
    const core::ElementPlace at = dialog.place();
    if (!showAddedOrWhy(pm.addElement(kind, title, at.place, at.groupId, at.index), kind,
                        title)) {
        return {};
    }
    emit documentModified();
    return {.made = NewFile::Made::Element, .title = title};
}

}  // namespace kalahari::gui
