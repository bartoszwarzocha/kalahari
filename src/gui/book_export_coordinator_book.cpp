// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_export_coordinator_book.cpp
/// @brief The book as the program has it, for the file or the printer: its texts, spreads and
///        groups with the open texts' unsaved changes, its set for a publisher, the text in
///        front, and the look the export takes from the settings

#include "kalahari/gui/book_export_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/page_start.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/publishing_texts.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/book_export.h"
#include "kalahari/editor/clipboard_handler.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/spread_look.h"
#include "kalahari/gui/book_styles.h"
#include "kalahari/gui/caption_coordinator.h"
#include "kalahari/gui/detail/book_export_coordinator_internal.h"
#include "kalahari/gui/dialogs/book_output_dialog.h"
#include "kalahari/gui/dialogs/export_book_dialog.h"
#include "kalahari/gui/footnote_coordinator.h"
#include "kalahari/gui/own_fields.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/publishing_set.h"

#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QUuid>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

using book_export::CoverOfBook;
using book_export::coverOfBook;

/// The style of the title of a part (a group of the book), when the book has it
constexpr const char* PART_TITLE_STYLE = "part_title";

/// The styles of the title of the book and of the names of the parts of the set for a
/// publisher: the headings of the first and of the second level
constexpr const char* SET_TITLE_STYLE = "heading_1";
constexpr const char* SET_PART_STYLE = "heading_2";
/// The style of the title of a text, when the book has it
constexpr const char* CHAPTER_TITLE_STYLE = "chapter_title";

/// The kinds whose texts get no title: the pages that have none in a printed book
bool isUntitledKind(const QString& kindId) {
    static const QSet<QString> kinds = {QStringLiteral("title_page"), QStringLiteral("copyright"),
                                        QStringLiteral("dedication"), QStringLiteral("motto")};
    return kinds.contains(kindId);
}

/// The title of part @p group, which goes before the first of its texts that goes
editor::ExportItem groupItem(const core::ProjectElement& group) {
    editor::ExportItem item;
    item.kind = editor::ExportItemKind::Group;
    item.elementId = group.id;
    item.title = group.title;
    item.titleStyle = QString::fromLatin1(PART_TITLE_STYLE);
    item.start = core::ProjectManager::pageStartOf(group);
    return item;
}

/// A list of elements on the way down the book: of a section of the book, or of a part
struct PartLevel {
    const QList<core::ProjectElement>* elements = nullptr;
    qsizetype next = 0;                          ///< Its next element
    const core::ProjectElement* part = nullptr;  ///< None: a section of the book
    bool titled = false;                         ///< The title of its part went
};

/// Add to @p items the titles of the parts of @p levels that have none yet: a text of theirs
/// goes, after them
void addPartTitles(std::vector<PartLevel>& levels, std::vector<editor::ExportItem>& items) {
    for (PartLevel& level : levels) {
        if (level.part != nullptr && !level.titled) {
            items.push_back(groupItem(*level.part));
            level.titled = true;
        }
    }
}

/// Give the spreads of @p book their pictures: the files of the materials they show, outside
/// the folder of images (editor::BookExport::pictures), turned as the Workshop shows them
void addSpreadPictures(const core::ProjectManager& projects, editor::BookExport& book) {
    for (editor::ExportItem& item : book.items) {
        if (item.kind != editor::ExportItemKind::Spread) {
            continue;
        }
        const core::ProjectElement* element = projects.findElement(item.elementId);
        const QString materialId =
            element != nullptr ? core::ProjectManager::spreadOf(*element).picture : QString();
        const core::ProjectElement* material =
            materialId.isEmpty() ? nullptr : projects.findElement(materialId);
        const QString file = material != nullptr ? projects.filePathOf(*material) : QString();
        if (file.isEmpty()) {
            continue;
        }
        // A source of its own, which no image of the texts has
        item.spread.picture =
            QStringLiteral("spread-%1/%2").arg(item.elementId, QFileInfo(file).fileName());
        item.spread.rotation = material->rotation;
        book.pictures.insert(item.spread.picture, file);
    }
}

/// Plain text @p text in KML: each line a paragraph
QString kmlOfText(const QString& text) {
    return QStringLiteral("<kml>") + editor::ClipboardHandler::textToKml(text) +
           QStringLiteral("</kml>");
}

/// The lasting identifier of the e-book of @p book of the open project: the same for the book
/// in each export, another for each book (a UUID made of the project's and the book's ids)
QString bookIdentifier(const core::ProjectManager& projects, const core::ProjectBook* book) {
    const core::BookProject* project = projects.project();
    if (project == nullptr || book == nullptr) {
        return {};
    }
    const QUuid projectId(project->id);
    // A project of an id that is not a UUID: its id in the namespace of the URLs
    static const QUuid urlNamespace(QStringLiteral("{6ba7b811-9dad-11d1-80b4-00c04fd430c8}"));
    const QUuid space =
        projectId.isNull() ? QUuid::createUuidV5(urlNamespace, project->id) : projectId;
    return QUuid::createUuidV5(space, book->id).toString(QUuid::WithoutBraces);
}

}  // namespace

editor::BookExport BookExportCoordinator::bookExport(
    const dialogs::ExportBookDialog::Choice& choice) const {
    using Content = dialogs::ExportBookDialog::Content;
    const core::ProjectManager& projects = m_book;
    const core::ProjectBook* projectBook = volumeOf(choice.volume);

    editor::BookExport book =
        bookExport(static_cast<const dialogs::BookOutputDialog::Layout&>(choice));
    book.annotationsAsComments = choice.comments;
    book.pdf = choice.pdf;
    book.copyImages = choice.copyImages;
    // An EPUB: its look, its font, its cover and its data. Its font is the editor's: the window
    // has no choice of it for an EPUB
    if (choice.format == editor::ExportFormat::Epub) {
        const auto& settings = core::SettingsManager::getInstance();
        book.fontFamily = QString::fromStdString(settings.get<std::string>("editor.fontFamily"));
    }
    // A file that shows a page at a time gets each spread as a text: its whole picture with
    // its caption
    if (choice.format != editor::ExportFormat::Pdf) {
        editor::spreadsAsTexts(book);
    }
    book.epub.bookStyles = choice.bookStyles;
    book.epub.embedFont = choice.embedFont;
    book.epub.coverImage = choice.coverImage;
    book.epub.isbn = choice.isbn;
    book.epub.publisher = choice.publisher;
    if (projectBook != nullptr) {
        if (const CoverOfBook cover = coverOfBook(projects, *projectBook);
            cover.description != nullptr) {
            book.epub.description = cover.description->description;
        }
        // The book's own identifier for the whole book; a part of it is another e-book
        if (choice.content == Content::Book) {
            book.epub.identifier = bookIdentifier(projects, projectBook);
        }
    }
    return book;
}

editor::BookExport BookExportCoordinator::bookExport(
    const dialogs::BookOutputDialog::Layout& layout) const {
    using Content = dialogs::BookOutputDialog::Content;
    const core::ProjectManager& projects = m_book;
    const auto& settings = core::SettingsManager::getInstance();
    const core::ProjectBook* projectBook = volumeOf(layout.volume);

    editor::BookExport book;
    if (projectBook != nullptr) {
        book.title = projectBook->title;
        book.author = projectBook->author;
        book.language = projectBook->language;
        book.imagesFolder = projects.imagesBaseFolder();
        book.customFields = own_fields::values(projects, *projectBook);
    }
    book.styles = bookParagraphStyles(m_book);
    // The pages of a PDF and of the print have the colors of the light paper (Settings >
    // Editor > Colors)
    book.colors = EditorPanel::themeColors();
    book.fontFamily = layout.fontFamily.isEmpty()
                          ? QString::fromStdString(settings.get<std::string>("editor.fontFamily"))
                          : layout.fontFamily;
    book.sceneBreak = editor::sceneBreakLookFromName(
        QString::fromStdString(settings.get<std::string>("editor.sceneBreak.style")));
    book.page = pageOfSettings();
    book.page.pageNumbers = layout.pageNumbers;
    book.textsOnNewPage = layout.newPage;
    book.titleHeadings = layout.titles;
    book.runningHead = layout.runningHead;
    //: The word before the text of a to-do in a comment of Word. In Polish: Do zrobienia
    book.annotationLabels.insert(editor::AnnotationKind::Todo, tr("To do"));
    //: The word before the text of a note in a comment of Word. In Polish: Notatka
    book.annotationLabels.insert(editor::AnnotationKind::Note, tr("Note"));

    const QHash<QString, const editor::BookEditor*> open = openEditors();
    if (layout.content == Content::Front) {
        addFrontText(open, book);
        addSpreadPictures(projects, book);
        return book;
    }
    if (projectBook == nullptr) {
        return book;
    }
    if (layout.content == Content::Set) {
        addSetItems(*projectBook, book);
        return book;
    }

    // The book, or its texts chosen in the window, in reading order with their groups
    const QSet<QString> chosen(layout.chosen.cbegin(), layout.chosen.cend());
    const QSet<QString>* wanted = layout.content == Content::Book ? nullptr : &chosen;
    addItems(projectBook->frontElements, wanted, open, book.items);
    addItems(projectBook->mainElements, wanted, open, book.items);
    addItems(projectBook->backElements, wanted, open, book.items);
    addSpreadPictures(projects, book);

    // The endnotes of a book that has them at its end
    book.endnotesAtBookEnd =
        std::ranges::any_of(book.items, [](const editor::ExportItem& item) {
            return item.kind == editor::ExportItemKind::Text && !item.footnotes.endnotesHere;
        });
    return book;
}

void BookExportCoordinator::addSetItems(const core::ProjectBook& volume,
                                        editor::BookExport& book) const {
    // The title of the book with its author, then each part under its name
    editor::ExportItem title;
    title.kind = editor::ExportItemKind::Text;
    title.title = PublishingSetContents::titleOf(m_book, &volume);
    title.titleStyle = QString::fromLatin1(SET_TITLE_STYLE);
    title.kml = kmlOfText(PublishingSetContents::aboutOf(m_book, &volume));
    book.items.push_back(title);
    for (const core::PublishingSetText& part : PublishingSetContents::textsOf(m_book, &volume)) {
        editor::ExportItem item;
        item.kind = editor::ExportItemKind::Text;
        item.title = part.heading;
        item.titleStyle = QString::fromLatin1(SET_PART_STYLE);
        item.kml = kmlOfText(part.text);
        book.items.push_back(item);
    }
}

editor::ExportItem BookExportCoordinator::textItem(
    const core::ProjectElement& element,
    const QHash<QString, const editor::BookEditor*>& open) const {
    editor::ExportItem item;
    item.kind = editor::ExportItemKind::Text;
    item.elementId = element.id;
    item.title = isUntitledKind(element.kind.kindId) ? QString() : element.title;
    item.titleStyle = QString::fromLatin1(CHAPTER_TITLE_STYLE);
    const editor::BookEditor* editor = open.value(element.id, nullptr);
    item.kml = editor != nullptr ? editor->toKml() : m_book.chapterText(element.id);
    if (m_captions != nullptr) {
        item.captions = m_captions->contextFor(element.id);
    }
    if (m_footnotes != nullptr) {
        item.footnotes = m_footnotes->contextFor(element.id);
    }
    item.start = core::ProjectManager::pageStartOf(element);
    return item;
}

editor::ExportItem BookExportCoordinator::spreadItem(const core::ProjectElement& element) const {
    // Its look; its picture comes with the pictures of the book (addSpreadPictures())
    const core::SpreadData data = core::ProjectManager::spreadOf(element);
    editor::ExportItem item;
    item.kind = editor::ExportItemKind::Spread;
    item.elementId = element.id;
    item.title = element.title;
    item.titleStyle = QString::fromLatin1(CHAPTER_TITLE_STYLE);
    item.start = core::PageStart::Left;
    item.inContents = data.inContents;
    item.spreadCaption = data.caption;
    item.spreadLabel = data.captionLabel;
    item.spreadText = data.captionText;
    if (m_captions != nullptr) {
        item.captions = m_captions->contextFor(element.id);
    }
    editor::SpreadLook& look = item.spread;
    look.toEdges = data.toEdges();
    look.fills = data.fills();
    look.cropX = data.cropX;
    look.cropY = data.cropY;
    look.zoom = data.zoom;
    look.gutter = data.gutter;
    look.pageNumbers = data.pageNumbers;
    if (data.caption) {
        look.caption =
            editor::spreadCaptionText(data.captionLabel, data.captionText, item.captions);
    }
    return item;
}

void BookExportCoordinator::addFrontText(const QHash<QString, const editor::BookEditor*>& open,
                                         editor::BookExport& book) const {
    // A spread in front
    if (const core::ProjectElement* spread = frontSpread()) {
        book.items.push_back(spreadItem(*spread));
        return;
    }
    const EditorPanel* front = m_currentEditor ? m_currentEditor() : nullptr;
    if (front == nullptr || front->getBookEditor() == nullptr) {
        return;
    }
    const QString elementId = front->property("elementId").toString();
    const core::ProjectElement* element =
        elementId.isEmpty() ? nullptr : m_book.findElement(elementId);
    if (element != nullptr) {
        book.items.push_back(textItem(*element, open));
        return;
    }
    // A file outside the book: its images are next to it, its numbers its own
    const QString path = front->property("standaloneFilePath").toString();
    editor::ExportItem item;
    item.kind = editor::ExportItemKind::Text;
    item.title = dialogBook().frontTitle;
    item.titleStyle = QString::fromLatin1(CHAPTER_TITLE_STYLE);
    item.kml = front->getBookEditor()->toKml();
    if (m_captions != nullptr) {
        item.captions = m_captions->contextFor(QString());
    }
    if (m_footnotes != nullptr) {
        item.footnotes = m_footnotes->contextFor(QString());
    }
    book.imagesFolder = path.isEmpty() ? QString() : QFileInfo(path).absolutePath();
    book.title = item.title;
    book.language = front->textLanguage();
    book.items.push_back(std::move(item));
}

std::optional<editor::ExportItem> BookExportCoordinator::itemOf(
    const core::ProjectElement& element,
    const QHash<QString, const editor::BookEditor*>& open) const {
    if (core::ProjectManager::formOf(element) == core::ElementForm::Text &&
        !element.file.isEmpty()) {
        return textItem(element, open);
    }
    if (core::ProjectManager::isSpread(element)) {
        return spreadItem(element);
    }
    if (core::ProjectManager::isContents(element)) {
        editor::ExportItem contents;
        contents.kind = editor::ExportItemKind::Contents;
        contents.elementId = element.id;
        contents.title = element.title;
        return contents;
    }
    return std::nullopt;
}

void BookExportCoordinator::addItems(const QList<core::ProjectElement>& elements,
                                     const QSet<QString>* chosen,
                                     const QHash<QString, const editor::BookEditor*>& open,
                                     std::vector<editor::ExportItem>& items) const {
    // The lists on the way down, each but the first inside a part
    std::vector<PartLevel> levels{
        {.elements = &elements, .next = 0, .part = nullptr, .titled = false}};
    while (!levels.empty()) {
        PartLevel& level = levels.back();
        if (level.next == level.elements->size()) {
            levels.pop_back();
            continue;
        }
        const core::ProjectElement& element = level.elements->at(level.next++);
        if (core::ProjectManager::formOf(element) == core::ElementForm::Group) {
            levels.push_back(
                {.elements = &element.elements, .next = 0, .part = &element, .titled = false});
            continue;
        }
        std::optional<editor::ExportItem> item =
            chosen == nullptr || chosen->contains(element.id) ? itemOf(element, open)
                                                              : std::nullopt;
        if (!item) {
            continue;
        }
        // A part goes with its title when any of its texts goes, before the first of them
        addPartTitles(levels, items);
        items.push_back(std::move(*item));
    }
}

}  // namespace kalahari::gui
