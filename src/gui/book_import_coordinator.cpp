// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_coordinator.cpp
/// @brief File > Import > DOCX, Markdown, Plain Text and Scrivener Project: the window of the
///        import, with the choice of the files in it, and the texts added to the open book or
///        to a new one

#include "kalahari/gui/book_import_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/book_import_texts.h"
#include "kalahari/gui/book_styles.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/archive_dialogs.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"
#include "kalahari/gui/section_words.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

constexpr const char* DOCX_COMMAND = "file.import.docx";
constexpr const char* MARKDOWN_COMMAND = "file.import.markdown";
constexpr const char* TEXT_COMMAND = "file.import.text";
constexpr const char* SCRIVENER_COMMAND = "file.import.scrivener";
constexpr const char* PLUGIN_COMMAND = "file.import.plugin";

/// Progress of the import: the styles and the images up to this, then the texts
constexpr int FILES_PROGRESS = 40;

/// The texts and the parts of @p texts, those inside the parts too (a part has texts in it, a
/// text none)
void countTexts(const std::vector<ImportedText>& texts, int* count, int* parts) {
    for (const ImportedText& text : texts) {
        if (text.kind && text.kind.kind->form == core::ElementForm::Group) {
            ++*parts;
            *count += static_cast<int>(text.texts.size());
        } else {
            ++*count;
        }
    }
}

/// The versions of @p texts, those of the texts of the parts too (a part has texts in it, a
/// text none)
int countVersions(const std::vector<ImportedText>& texts) {
    int count = 0;
    for (const ImportedText& text : texts) {
        count += static_cast<int>(text.versions.size());
        for (const ImportedText& inPart : text.texts) {
            count += static_cast<int>(inPart.versions.size());
        }
    }
    return count;
}

/// The first text of the elements the import added: a part's first text
QString firstTextOf(const core::ProjectManager& book, const QStringList& added) {
    for (const QString& id : added) {
        const core::ProjectElement* element = book.findElement(id);
        if (element == nullptr) {
            continue;
        }
        if (core::ProjectManager::formOf(*element) != core::ElementForm::Group) {
            return id;
        }
        if (!element->elements.isEmpty()) {
            return element->elements.front().id;
        }
    }
    return QString();
}

/// Add the new styles @p made to @p book, as @p outcome says; false, with @p problem and
/// @p details, when they cannot be saved
bool addNewStyles(core::ProjectManager& book, const QList<core::BookParagraphStyle>& made,
                  dialogs::ImportBookDialog::Outcome* outcome, QString* problem,
                  QStringList* details) {
    QList<core::BookParagraphStyle> entries = book.paragraphStyles();
    entries += made;
    if (!book.setParagraphStyles(entries)) {
        //: In Polish: Kalahari nie może dodać nowych stylów do książki.
        *problem = BookImportCoordinator::tr("Kalahari cannot add the new styles to the book.");
        *details << QStringLiteral("Import: the new styles could not be saved");
        return false;
    }
    for (const core::BookParagraphStyle& style : made) {
        outcome->added.styles << style.id;
    }
    outcome->styles = static_cast<int>(made.size());
    return true;
}

/// How the texts of each of @p files are written: as @p kml says, with the styles @p styles of
/// the book and @p mapping of the styles of the files; the images of each file go to the
/// book's folder of images, and their sources to @p images
std::vector<editor::ImportKmlOptions> fileOptions(const core::ProjectManager& book,
                                                  const editor::ImportKmlOptions& kml,
                                                  const std::vector<ImportFile>& files,
                                                  const editor::ParagraphStyleSet& styles,
                                                  const QHash<QString, QString>& mapping,
                                                  const dialogs::ArchiveDialog::Progress& progress,
                                                  QStringList* images) {
    std::vector<editor::ImportKmlOptions> options;
    for (size_t i = 0; i < files.size(); ++i) {
        editor::ImportKmlOptions each = kml;
        each.bookStyles = styles;
        if (files[i].isRead()) {
            each.imageSources = saveImportedImages(book, *files[i].document, images);
            each.styles = fileMapping(*files[i].document, mapping);
        }
        options.push_back(std::move(each));
        if (progress) {
            progress(static_cast<int>(FILES_PROGRESS * (i + 1) / std::max<size_t>(1, files.size())));
        }
    }
    return options;
}

/// Add the texts to @p book: the new styles of the mapping, the images of the files, then the
/// texts at @p place; with @p newBook, in place of the elements a new book starts with
bool addTexts(core::ProjectManager& book, const dialogs::ImportBookDialog::Choice& choice,
              const std::vector<ImportFile>& files, const std::vector<ImportRow>& rows,
              const ImportKinds& kinds, ImportPlace place, bool newBook,
              const dialogs::ArchiveDialog::Progress& progress,
              dialogs::ImportBookDialog::Outcome* outcome, QString* problem, QStringList* details) {
    auto& logger = core::Logger::getInstance();
    ImportedElements& added = outcome->added;

    // The new styles of the book the writer chose for styles of the files
    QHash<QString, QString> mapping = choice.styles;
    editor::ParagraphStyleSet styles = choice.kml.bookStyles;
    const QList<core::BookParagraphStyle> made = newBookStyles(files, &mapping, styles);
    if (!made.isEmpty()) {
        if (!addNewStyles(book, made, outcome, problem, details)) {
            return false;
        }
        styles = bookParagraphStyles(book);
    }

    // The images of each file in the book's folder of images, and how its texts are written
    const std::vector<editor::ImportKmlOptions> options =
        fileOptions(book, choice.kml, files, styles, mapping, progress, &added.images);
    outcome->images = static_cast<int>(added.images.size());

    const std::vector<ImportedText> texts =
        importedTexts(files, rows, kinds, options, choice.details);
    if (newBook) {
        clearNewBookStart(book, texts);
        place.at = {core::BookPlace::Main, QString(),
                    book.book() ? book.book()->mainElements.size() : 0};
    }
    countTexts(texts, &outcome->texts, &outcome->parts);
    if (place.otherFiles) {
        outcome->parts = 0;  // the texts of the parts one after another
    }
    if (!addImportedTexts(book, texts, place, &added)) {
        // What the import added before goes: the book is as it was
        //: In Polish: Nie udało się dodać do książki wszystkich tekstów, więc to, co import
        //: dodał, zostało usunięte. Import przerywa rodzaj tekstu, którego książka nie może mieć
        //: w tym miejscu, albo plik, którego nie można zapisać.
        *problem = BookImportCoordinator::tr(
            "Kalahari could not add every text to the book, so it took out those it had added. A "
            "kind of text "
            "the book cannot have there, or a file that cannot be written, stops the import.");
        *details << QStringLiteral(
            "Import: addImportedTexts() failed at a text; the log has which");
        logger.error("Import: a text could not be added; the import is taken out");
        removeImported(book, added);
        *outcome = dialogs::ImportBookDialog::Outcome();
        return false;
    }
    outcome->versions = countVersions(texts);
    outcome->firstText = firstTextOf(book, added.elements);
    // The research of a project in the Workshop: one that cannot be added does not stop the
    // import, the result says so
    if (choice.research) {
        const std::vector<ImportedMaterial> materials = importedMaterials(files, options);
        outcome->lostMaterials = addImportedMaterials(book, materials, &added);
        outcome->materials = static_cast<int>(materials.size()) - outcome->lostMaterials;
    }
    if (progress) {
        progress(100);
    }
    logger.info("Import: {} texts in {} parts, {} versions, {} images, {} new styles, {} materials",
                outcome->texts, outcome->parts, outcome->versions, outcome->images,
                outcome->styles, outcome->materials);
    return true;
}

}  // namespace

BookImportCoordinator::BookImportCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                             Window window, QWidget* parent)
    : QObject(parent),
      m_book(book),
      m_commands(commands),
      m_window(std::move(window)),
      m_parent(parent) {}

void BookImportCoordinator::connectCommands() {
    for (const auto& [id, format] : {std::pair{DOCX_COMMAND, ImportFormat::Docx},
                                     std::pair{MARKDOWN_COMMAND, ImportFormat::Markdown},
                                     std::pair{TEXT_COMMAND, ImportFormat::PlainText},
                                     std::pair{SCRIVENER_COMMAND, ImportFormat::Scrivener}}) {
        if (Command* command = m_commands.getCommand(id)) {
            command->execute = [this, format = format]() {
                importFormat(format);
            };
            // The menus are made before: their items are greyed out until told (test of 22.11)
            m_commands.updateActionState(id);
        }
    }
    // Other Formats: those of the plugins, greyed out while no plugin has one
    if (Command* command = m_commands.getCommand(PLUGIN_COMMAND)) {
        command->execute = [this]() { importPluginFormat(); };
        command->isEnabled = []() { return !pluginImportFormats().empty(); };
        command->disabledReason = []() {
            //: Why File > Import > Other Formats is greyed out. In Polish: Żadna wtyczka nie
            //: importuje innych formatów.
            return tr("No plugin imports other formats.");
        };
        m_commands.updateActionState(PLUGIN_COMMAND);
    }
}

void BookImportCoordinator::importPluginFormat() {
    const std::vector<PluginImportFormat> formats = pluginImportFormats();
    if (formats.empty()) {
        return;
    }
    // The window of the import at once: its list of the formats chooses another one, Add...
    // the files (test of 24.11)
    importFiles(ImportFormat::Plugin, {}, formats.front().id);
}

void BookImportCoordinator::importFormat(ImportFormat format) {
    if (format == ImportFormat::Plugin) {
        importPluginFormat();
        return;
    }
    // The window of the import at once, its Add... chooses the files of the format (test of
    // 24.11)
    importFiles(format, {});
}

void BookImportCoordinator::importFiles(ImportFormat format, const QStringList& files,
                                        const QString& plugin) {
    dialogs::ImportBookDialog::Actions actions;
    actions.import = std::bind_front(&BookImportCoordinator::importChosen, this);
    actions.undo = std::bind_front(&BookImportCoordinator::undoImport, this);
    actions.showInNavigator = std::bind_front(&BookImportCoordinator::showImported, this);
    actions.openFirstText = std::bind_front(&BookImportCoordinator::openFirstImported, this);
    std::unique_ptr<dialogs::ImportBookDialog> dialog =
        format == ImportFormat::Plugin
            ? std::make_unique<dialogs::ImportBookDialog>(dialogBook(),
                                                          core::ProjectManager::installedBookTypes(),
                                                          plugin, files, std::move(actions),
                                                          m_parent)
            : std::make_unique<dialogs::ImportBookDialog>(dialogBook(),
                                                          core::ProjectManager::installedBookTypes(),
                                                          format, files, std::move(actions),
                                                          m_parent);
    dialog->exec();

    // A new book opens when the window closes, as a book of File > Open Book
    const QString made = dialog->outcome().bookFile;
    if (!made.isEmpty() && m_window.openBook) {
        m_window.openBook(made);
    }
}

bool BookImportCoordinator::importChosen(const dialogs::ImportBookDialog::Choice& choice,
                                         const std::vector<ImportFile>& files,
                                         const std::vector<ImportRow>& rows,
                                         const ImportKinds& kinds,
                                         const dialogs::ArchiveDialog::Progress& progress,
                                         dialogs::ImportBookDialog::Report* report) {
    if (choice.target == dialogs::ImportBookDialog::Target::NewBook) {
        return importIntoNewBook(choice, files, rows, kinds, progress, &report->outcome,
                                 &report->problem, &report->details);
    }
    const bool done = importInto(m_book, choice, files, rows, kinds, progress, &report->outcome,
                                 &report->problem, &report->details);
    if (done && m_window.refresh) {
        m_window.refresh();
    }
    return done;
}

bool BookImportCoordinator::undoImport(const dialogs::ImportBookDialog::Outcome& outcome) {
    const bool undone = removeImported(m_book, outcome.added);
    core::Logger::getInstance().info("Import: undone{}",
                                     undone ? "" : ", but not every file was deleted");
    if (m_window.refresh) {
        m_window.refresh();
    }
    return undone;
}

void BookImportCoordinator::showImported(const dialogs::ImportBookDialog::Outcome& outcome) const {
    if (m_window.showElement && !outcome.added.elements.isEmpty()) {
        m_window.showElement(outcome.added.elements.front());
    }
}

void BookImportCoordinator::openFirstImported(
    const dialogs::ImportBookDialog::Outcome& outcome) const {
    if (m_window.openElement && !outcome.firstText.isEmpty()) {
        m_window.openElement(outcome.firstText);
    }
}

dialogs::ImportBookDialog::Book BookImportCoordinator::dialogBook() const {
    dialogs::ImportBookDialog::Book book;
    const core::ProjectManager& pm = m_book;
    const core::BookProject* project = pm.isProjectOpen() ? pm.project() : nullptr;
    const core::ProjectBook* projectBook = project != nullptr ? pm.book() : nullptr;
    if (projectBook == nullptr) {
        return book;
    }
    //: The title of a book without one. In Polish: Książka
    book.title = projectBook->title.trimmed().isEmpty() ? tr("Book") : projectBook->title;
    book.language = projectBook->language;
    book.readOnly = pm.isReadOnly();
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        // A book without sections has no rows of its parts
        book.sections.append(
            {place, projectBook->partsLayer ? projectBook->sectionName(place) : QString(),
             SectionWords::forPart(projectBook, place),
             project->elementsIn(place, pm.currentBookIndex())});
    }
    book.kinds = importKindsOf(pm);
    if (book.kinds.main) {
        book.place = pm.newPlaceOf(book.kinds.main, core::BookPlace::Main);
    }
    book.styles = bookParagraphStyles(pm);
    return book;
}

bool BookImportCoordinator::importInto(core::ProjectManager& book,
                                       const dialogs::ImportBookDialog::Choice& choice,
                                       const std::vector<ImportFile>& files,
                                       const std::vector<ImportRow>& rows, const ImportKinds& kinds,
                                       const dialogs::ArchiveDialog::Progress& progress,
                                       dialogs::ImportBookDialog::Outcome* outcome,
                                       QString* problem, QStringList* details) {
    if (!book.canChange()) {
        //: In Polish: Żadna książka nie jest otwarta do zmian.
        *problem = tr("No book is open for changes.");
        return false;
    }
    ImportPlace place;
    place.otherFiles = choice.target == dialogs::ImportBookDialog::Target::OtherFiles;
    place.at = choice.place;
    return addTexts(book, choice, files, rows, kinds, place, false, progress, outcome, problem,
                    details);
}

bool BookImportCoordinator::importIntoNewBook(const dialogs::ImportBookDialog::Choice& choice,
                                              const std::vector<ImportFile>& files,
                                              const std::vector<ImportRow>& rows,
                                              const ImportKinds& kinds,
                                              const dialogs::ArchiveDialog::Progress& progress,
                                              dialogs::ImportBookDialog::Outcome* outcome,
                                              QString* problem, QStringList* details) {
    core::NewProject request;
    request.parentDir = choice.newBook.folder;
    request.title = choice.newBook.title;
    request.author = choice.newBook.author;
    request.language = choice.newBook.language;
    request.typeId = choice.newBook.typeId;
    request.createSubfolder = true;

    // The book of its own, closed after the import: the window opens it as any other book
    core::ProjectManager book;
    QStringList problems;
    if (!book.createProject(request, &problems)) {
        //: %1: the title of the new book. In Polish: Kalahari nie może utworzyć książki „%1”.
        *problem = tr("Kalahari cannot make the book \"%1\".").arg(request.title);
        *details = problems;
        return false;
    }
    const QString manifest = book.getManifestPath();
    ProgramFolders::remember(ProgramFolders::Operation::NewBook, choice.newBook.folder);
    ImportPlace place;
    const bool done = addTexts(book, choice, files, rows, kinds, place, true, progress, outcome,
                               problem, details);
    book.closeProject(true);
    if (!done) {
        //: After the texts that could not be added to a new book; %1: its folder. In Polish:
        //: Książka powstała w folderze %1 bez tych tekstów.
        problem->append(QLatin1Char(' ') +
                        tr("The book was made in the folder %1 without them.")
                            .arg(QDir::toNativeSeparators(QFileInfo(manifest).absolutePath())));
        return false;
    }
    outcome->bookFile = manifest;
    outcome->added = ImportedElements();  // a new book has no Undo Import: it can be deleted
    return true;
}

}  // namespace kalahari::gui
