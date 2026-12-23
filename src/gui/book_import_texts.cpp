// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_texts.cpp
/// @brief The texts of an imported file added to a book, and taken out again

#include <kalahari/gui/book_import_texts.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/chapter_versions.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/editor/book_import.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/text_images.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

bool sameKind(const core::KindRef& a, const core::KindRef& b) {
    return a.kind == b.kind && a.package == b.package;
}

/// Whether a kind is offered in a list of the book (or inside its group) now
bool offeredAt(const core::ProjectManager& book, const core::KindRef& kind, core::BookPlace place,
               const QString& groupId) {
    const QList<core::KindRef> kinds = book.kindsFor(place, groupId);
    return std::ranges::any_of(kinds,
                               [&kind](const core::KindRef& each) { return sameKind(each, kind); });
}

/// The place a text of a kind goes to when the writer's place is not for it: its kind's place in
/// the part of the book the place is in, else in the first part that offers it
std::optional<core::ElementPlace> placeOfKind(const core::ProjectManager& book, const core::KindRef& kind,
                                              core::BookPlace preferred) {
    if (offeredAt(book, kind, preferred, QString())) {
        return book.newPlaceOf(kind, preferred);
    }
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        if (offeredAt(book, kind, place, QString())) {
            return book.newPlaceOf(kind, place);
        }
    }
    return std::nullopt;
}

/// Whether a KML text has no characters in it, only its elements
bool withoutText(const QString& kml) {
    static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
    return QString(kml).remove(tags).trimmed().isEmpty();
}

/// The files of the book's folder of images, by name
QSet<QString> imageFiles(const QString& folder) {
    QSet<QString> names;
    const QDir images(folder + QLatin1Char('/') + QLatin1String(editor::IMAGES_FOLDER));
    for (const QString& name : images.entryList(QDir::Files)) {
        names.insert(name);
    }
    return names;
}

/// The notes and the versions of an imported text or part (a part keeps its notes as its
/// description); what cannot be written is left out, and the log says so
void addDetails(core::ProjectManager& book, const QString& id, const ImportedText& text) {
    auto& logger = core::Logger::getInstance();
    if (!text.notes.isEmpty() && !book.setNotes(id, text.notes)) {
        logger.warn("Import: the notes of '{}' could not be saved", text.title.toStdString());
    }
    if (text.versions.empty()) {
        return;
    }
    std::optional<core::ChapterVersions> versions = book.versionsOf(id);
    if (!versions) {
        logger.warn("Import: '{}' can have no versions", text.title.toStdString());
        return;
    }
    for (const ImportedVersion& version : text.versions) {
        core::ChapterVersion about;
        about.origin = core::VersionOrigin::Manual;
        about.name = version.name;
        if (!versions->add(version.kml, about, version.created)) {
            logger.warn("Import: a version of '{}' could not be saved", text.title.toStdString());
        }
    }
}

/// The kind of the Workshop of the book with the id @p id; none: the book has none
core::KindRef workshopKind(const core::ProjectManager& book, const QString& id) {
    const core::BookProject* project = book.project();
    if (project == nullptr) {
        return {};
    }
    const QList<core::KindRef> kinds =
        project->kindsIn(core::ProjectManager::installedBookTypes(), core::BookPlace::Workshop);
    const auto found = std::ranges::find_if(kinds, [&id](const core::KindRef& kind) {
        return kind && kind.kind->id == id && !kind.kind->retired;
    });
    return found != kinds.end() ? *found : core::KindRef();
}

/// Whether an imported text is a part, with texts in it
bool isGroup(const ImportedText& text) {
    return text.kind && text.kind.kind->form == core::ElementForm::Group;
}

/// Where in a list an imported text of a kind (not empty) goes: at the start, the end or anywhere
core::KindPosition positionOf(const ImportedText& text) {
    return isGroup(text) ? core::KindPosition::Any : text.kind.kind->position;
}

/// Where a text of a kind (not empty) goes when the writer put it at @p at: there, or at the place of its kind
/// when it has a place of its own or the writer's place cannot have it; none: the book has no place for it
std::optional<core::ElementPlace> placeOfText(const core::ProjectManager& book, const ImportedText& text,
                                              const core::ElementPlace& at) {
    if (offeredAt(book, text.kind, at.place, at.groupId) &&
        (positionOf(text) == core::KindPosition::Any || !at.groupId.isEmpty())) {
        return at;
    }
    return placeOfKind(book, text.kind, at.place);
}

/// Add a text, or a part without the texts in it, at @p place, with its details: its id; empty when the book
/// did not take it
QString addElementOf(core::ProjectManager& book, const ImportedText& text, const core::ElementPlace& place) {
    const bool group = isGroup(text);
    const std::optional<QString> content = group ? std::nullopt : std::optional<QString>(text.kml);
    const QString id = book.addElement(text.kind, text.title, place.place, place.groupId, place.index,
                                       {.text = content, .status = group ? QString() : text.status});
    if (id.isEmpty()) {
        core::Logger::getInstance().warn("Import: '{}' could not be added to the book", text.title.toStdString());
        return id;
    }
    addDetails(book, id, text);
    return id;
}

/// Whether the next text goes after one put at @p place in the list of @p at: a text of the start (a prologue)
/// put before the place moves the place on, one of the end (an epilogue) put at it does not
bool movesOn(const core::ElementPlace& place, const core::ElementPlace& at, core::KindPosition position) {
    return place.index < at.index || (place.index == at.index && position != core::KindPosition::End);
}

/// The texts and every text in their parts, depth first: each part before the texts in it, which come before its
/// next sibling
QList<const ImportedText*> allTextsIn(const std::vector<ImportedText>& texts) {
    QList<const ImportedText*> all;
    // The texts still to take, the next one last
    QList<const ImportedText*> waiting;
    const auto wait = [&waiting](const std::vector<ImportedText>& list) {
        for (const ImportedText& text : std::views::reverse(list)) {
            waiting.append(&text);
        }
    };
    wait(texts);
    while (!waiting.isEmpty()) {
        const ImportedText* text = waiting.takeLast();
        all.append(text);
        wait(text->texts);
    }
    return all;
}

/// Add a text, or a part without the texts in it, at @p at, which moves on after it; @p top and @p added as in
/// addTexts()
/// @return The start of the list of the element added, where the texts of a part go; none: the book did not take it
std::optional<core::ElementPlace> addImportedText(core::ProjectManager& book, const ImportedText& text,
                                                  core::ElementPlace& at, bool top, QStringList* added) {
    if (!text.kind) {
        return std::nullopt;
    }
    // A kind with a place of its own, or one the writer's place cannot have, goes to its place
    const std::optional<core::ElementPlace> place = placeOfText(book, text, at);
    if (!place) {
        return std::nullopt;
    }
    const QString id = addElementOf(book, text, *place);
    if (id.isEmpty()) {
        return std::nullopt;
    }
    const bool sameList = place->place == at.place && place->groupId == at.groupId;
    if (added != nullptr && (top || !sameList)) {
        added->append(id);
    }
    if (sameList && movesOn(*place, at, positionOf(text))) {
        ++at.index;
    }
    return core::ElementPlace{.place = place->place, .groupId = id, .index = 0};
}

/// Imported texts of one list being added to the book: the next of them and where it goes
struct TextsAdding {
    const std::vector<ImportedText>* texts = nullptr;
    std::size_t next = 0;
    core::ElementPlace at;
    bool top = false;  ///< Texts of the import itself, not of a part it adds
};

/// Add the texts to a list of the book from a place on
/// @param top Texts of the import itself, not of a part it adds: each one is in @p added; of a
///        part only those that go out of it (a prologue) are, as the part takes the others with it
bool addTexts(core::ProjectManager& book, const std::vector<ImportedText>& texts, const core::ElementPlace& at,
              bool top, QStringList* added) {
    // In their order, each after the one before; the texts of a part in it, right after it
    std::vector<TextsAdding> lists{{.texts = &texts, .next = 0, .at = at, .top = top}};
    while (!lists.empty()) {
        TextsAdding& list = lists.back();
        if (list.next == list.texts->size()) {
            lists.pop_back();
            continue;
        }
        const ImportedText& text = list.texts->at(list.next++);
        const std::optional<core::ElementPlace> inside = addImportedText(book, text, list.at, list.top, added);
        if (!inside) {
            return false;
        }
        if (isGroup(text)) {
            lists.push_back({.texts = &text.texts, .next = 0, .at = *inside, .top = false});
        }
    }
    return true;
}

/// Add a text (not a part) as a file of the book outside its text
bool addFile(core::ProjectManager& book, const ImportedText& text, QStringList* added) {
    const QString id = book.addBookFile(text.title);
    if (id.isEmpty()) {
        return false;
    }
    if (added != nullptr) {
        added->append(id);
    }
    if (!text.kml.isEmpty()) {
        book.setChapterContent(id, text.kml);
        if (!book.saveChapterContent(id)) {
            return false;
        }
    }
    addDetails(book, id, text);
    return true;
}

/// Add the texts, those of the parts too, as files of the book outside its text
bool addFiles(core::ProjectManager& book, const std::vector<ImportedText>& texts, QStringList* added) {
    return std::ranges::all_of(allTextsIn(texts), [&book, added](const ImportedText* text) {
        return isGroup(*text) || addFile(book, *text, added);
    });
}

/// The kinds of the texts, those in the parts too
QSet<const core::ElementKind*> kindsOf(const std::vector<ImportedText>& texts) {
    QSet<const core::ElementKind*> kinds;
    for (const ImportedText* text : allTextsIn(texts)) {
        if (text->kind) {
            kinds.insert(text->kind.kind);
        }
    }
    return kinds;
}

/// The texts at the start of a new book that the import replaces: those of the kinds @p imported, and the
/// empty texts of the main kind
QStringList newBookStart(const core::ProjectManager& book, const core::ProjectBook& first,
                         const QSet<const core::ElementKind*>& imported) {
    const core::KindRef main = book.mainTextKind();
    QStringList start;
    for (const QList<core::ProjectElement>* elements :
         {&first.frontElements, &first.mainElements, &first.backElements}) {
        for (const core::ProjectElement& element : *elements) {
            const core::KindRef kind = core::ProjectManager::kindOf(element);
            if (kind && kind.kind->form == core::ElementForm::Text &&
                (imported.contains(kind.kind) || (sameKind(kind, main) && withoutText(book.chapterText(element.id))))) {
                start << element.id;
            }
        }
    }
    return start;
}

}  // namespace

std::vector<editor::KindTitle> importKindTitles(const core::ProjectManager& book) {
    const core::BookProject* project = book.project();
    if (project == nullptr) {
        return {};
    }
    QList<core::KindRef> kinds;
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        kinds += project->kindsIn(core::ProjectManager::installedBookTypes(), place);
    }
    return importKindTitles(kinds, book.mainTextKind());
}

std::vector<editor::KindTitle> importKindTitles(const QList<core::KindRef>& kinds, const core::KindRef& main) {
    std::vector<editor::KindTitle> titles;
    QSet<QString> seen;
    for (const core::KindRef& kind : kinds) {
        if (!kind || kind.kind->form != core::ElementForm::Text || kind.kind->isCard() || sameKind(kind, main) ||
            seen.contains(kind.reference())) {
            continue;
        }
        seen.insert(kind.reference());
        editor::KindTitle title;
        title.kind = kind.reference();
        for (const QString& name : kind.kind->name.values) {
            if (!name.trimmed().isEmpty() && !title.titles.contains(name, Qt::CaseInsensitive)) {
                title.titles << name;
            }
        }
        if (!title.titles.isEmpty()) {
            titles.push_back(std::move(title));
        }
    }
    return titles;
}

std::vector<QString> saveImportedImages(const core::ProjectManager& book, const editor::ImportDocument& document,
                                        QStringList* written) {
    std::vector<QString> sources(document.images.size());
    editor::ImageStore store;
    store.setFolder(book.imagesBaseFolder());
    if (!store.hasFolder()) {
        return sources;
    }
    const QSet<QString> before = imageFiles(store.folder());
    for (size_t i = 0; i < document.images.size(); ++i) {
        const editor::ImportImage& image = document.images[i];
        if (image.data.isEmpty()) {
            continue;
        }
        QString name = QFileInfo(image.fileName).fileName();
        if (name.isEmpty()) {
            name = QStringLiteral("image%1.png").arg(i + 1);
        }
        sources[i] = store.addData(image.data, name);
        const QString file = QFileInfo(sources[i]).fileName();
        if (written != nullptr && !sources[i].isEmpty() && !before.contains(file) &&
            !written->contains(sources[i])) {
            written->append(sources[i]);
        }
    }
    return sources;
}

bool addImportedTexts(core::ProjectManager& book, const std::vector<ImportedText>& texts, const ImportPlace& place,
                      ImportedElements* added) {
    if (book.project() == nullptr) {
        return false;
    }
    QStringList ids;
    const bool done = place.otherFiles ? addFiles(book, texts, &ids) : addTexts(book, texts, place.at, true, &ids);
    if (added != nullptr) {
        added->elements += ids;
    }
    return done;
}

int addImportedMaterials(core::ProjectManager& book, const std::vector<ImportedMaterial>& materials,
                         ImportedElements* added) {
    auto& logger = core::Logger::getInstance();
    const QString note = QStringLiteral("work_note");
    int failed = 0;
    for (const ImportedMaterial& material : materials) {
        const bool text = material.kind == note;
        core::KindRef kind = workshopKind(book, material.kind);
        if (!kind && !text) {
            kind = workshopKind(book, QStringLiteral("other_file"));
        }
        QString id;
        if (!kind) {
            logger.warn("Import: the book has no kind {} for '{}'", material.kind.toStdString(),
                        material.title.toStdString());
        } else if (text) {
            id = book.addElement(kind, material.title, core::BookPlace::Workshop, QString(), -1,
                                 {.text = material.kml});
        } else {
            core::NewMaterial made;
            made.title = material.title;
            made.filePath = material.file;
            made.description = material.description;
            id = book.addMaterial(made, kind);
        }
        if (id.isEmpty()) {
            logger.warn("Import: '{}' could not be added to the Workshop", material.title.toStdString());
            ++failed;
            continue;
        }
        if (added != nullptr) {
            added->elements << id;
        }
        if (text) {
            ImportedText details;
            details.title = material.title;
            details.notes = material.notes;
            addDetails(book, id, details);
        }
    }
    return failed;
}

void clearNewBookStart(core::ProjectManager& book, const std::vector<ImportedText>& texts) {
    const core::ProjectBook* first = book.book();
    if (first == nullptr) {
        return;
    }
    for (const QString& id : newBookStart(book, *first, kindsOf(texts))) {
        book.discardChapterContent(id);
        if (const std::optional<core::ProjectElement> element = book.removeElement(id)) {
            for (const QString& file : book.filesOf(*element)) {
                QFile::remove(file);
            }
        }
    }
}

bool removeImported(core::ProjectManager& book, const ImportedElements& imported) {
    bool removedAll = true;
    for (auto it = imported.elements.crbegin(); it != imported.elements.crend(); ++it) {
        book.discardChapterContent(*it);
        const std::optional<core::ProjectElement> element = book.removeElement(*it);
        if (!element) {
            removedAll = false;
            continue;
        }
        const QStringList files = book.filesOf(*element);
        for (const QString& file : files) {
            removedAll = QFile::remove(file) && removedAll;
        }
        removedAll = book.deleteVersionsOf(files, false).isEmpty() && removedAll;
    }
    editor::ImageStore store;
    store.setFolder(book.imagesBaseFolder());
    for (const QString& source : imported.images) {
        if (const QString file = store.filePath(source); !file.isEmpty() && QFileInfo::exists(file)) {
            removedAll = QFile::remove(file) && removedAll;
        }
    }
    if (!imported.styles.isEmpty()) {
        QList<core::BookParagraphStyle> styles = book.paragraphStyles();
        styles.removeIf([&imported](const core::BookParagraphStyle& style) { return imported.styles.contains(style.id); });
        removedAll = book.setParagraphStyles(styles) && removedAll;
    }
    return removedAll;
}

}  // namespace kalahari::gui
