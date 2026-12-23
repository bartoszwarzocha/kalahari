// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_export_coordinator.cpp
/// @brief File > Export > DOCX, PDF, Markdown and EPUB, and File > Print: the windows of the
///        export and of the print, the files and the printers (the book as the program has it
///        for the file or the printer: book_export_coordinator_book.cpp)

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/extension_points.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/plugin_host.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/volume_materials.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/book_export.h"
#include "kalahari/editor/book_pages.h"
#include "kalahari/editor/book_print.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/editor/editor_types.h"
#include "kalahari/gui/book_export_coordinator.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/detail/book_export_coordinator_internal.h"
#include "kalahari/gui/dialogs/archive_dialogs.h"
#include "kalahari/gui/dialogs/book_output_dialog.h"
#include "kalahari/gui/dialogs/export_book_dialog.h"
#include "kalahari/gui/dialogs/print_book_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/plugin_coordinator.h"
#include "kalahari/gui/printer_driver.h"
#include "kalahari/gui/publishing_set.h"
#include "kalahari/gui/utils/language_names.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QFileInfo>
#include <QPageLayout>
#include <QPrinter>
#include <QPrinterInfo>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextDocument>

#include <array>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

using book_export::CoverOfBook;
using book_export::coverOfBook;

constexpr const char* DOCX_COMMAND = "file.export.docx";
constexpr const char* PDF_COMMAND = "file.export.pdf";
constexpr const char* MARKDOWN_COMMAND = "file.export.markdown";
constexpr const char* EPUB_COMMAND = "file.export.epub";
constexpr const char* PRINT_COMMAND = "file.print";

/// The place of chosen material @p element of the cover of @p project as the design of the
/// front of an e-book: the design of the front before that of the whole cover, of its volume
/// before one of the whole series; -1: no such design
int designRank(const core::BookProject& project, const core::ProjectElement& element) {
    using core::CoverMaterial;
    const core::CoverData& data = element.cover;
    const bool front = data.place == QLatin1String(CoverMaterial::FRONT);
    if (data.part != QLatin1String(CoverMaterial::DESIGN) || element.file.isEmpty() ||
        (!front && data.place != QLatin1String(CoverMaterial::WHOLE))) {
        return -1;
    }
    return (core::VolumeMaterials::volumeOf(project, element).isEmpty() ? 2 : 0) +
           (front ? 0 : 1);
}

/// The place of chosen material @p element of the cover of @p project as the description of
/// an e-book: the description of the back before that of a flap, of its volume before one of
/// the whole series; -1: no description with a text
int descriptionRank(const core::BookProject& project, const core::ProjectElement& element) {
    using core::CoverMaterial;
    const core::CoverData& data = element.cover;
    if (data.part != QLatin1String(CoverMaterial::BLURB) ||
        element.description.trimmed().isEmpty()) {
        return -1;
    }
    return (core::VolumeMaterials::volumeOf(project, element).isEmpty() ? 2 : 0) +
           (data.place == QLatin1String(CoverMaterial::BACK) ? 0 : 1);
}

/// The pages of the print with the export they show, which they need while they live
struct PrintedBook {
    editor::BookExport book;
    std::unique_ptr<editor::BookPages> pages;
};

/// The state of a printer, as the window says it
dialogs::PrintBookDialog::PrinterState stateOf(QPrinter::PrinterState state) {
    using State = dialogs::PrintBookDialog::PrinterState;
    switch (state) {
        case QPrinter::Active:
            return State::Printing;
        case QPrinter::Aborted:
            return State::Stopped;
        case QPrinter::Error:
            return State::Error;
        case QPrinter::Idle:
            break;
    }
    return State::Ready;
}

/// How the printer prints on both sides: by itself, or on one side (also by hand, when the
/// window gives the fronts and the backs one after the other)
QPrinter::DuplexMode duplexModeOf(dialogs::PrintBookDialog::Duplex duplex) {
    using Duplex = dialogs::PrintBookDialog::Duplex;
    switch (duplex) {
        case Duplex::LongEdge:
            return QPrinter::DuplexLongSide;
        case Duplex::ShortEdge:
            return QPrinter::DuplexShortSide;
        case Duplex::None:
        case Duplex::Manual:
            break;
    }
    return QPrinter::DuplexNone;
}

/// The printer @p printer set for @p paper, lying sideways or not, on the whole sheet: its
/// minimum margins say where it prints
void setPaper(QPrinter& printer, const QPageSize& paper, bool sideways) {
    printer.setFullPage(true);
    printer.setPageSize(paper);
    printer.setPageOrientation(sideways ? QPageLayout::Landscape : QPageLayout::Portrait);
}

/// The set for a publisher of @p projects in @p shown, as one text: its title and its parts
void addSetOf(const core::ProjectManager& projects, const core::ProjectBook& volume,
              dialogs::ExportBookDialog::Book& shown) {
    shown.setParts = static_cast<int>(PublishingSetContents::textsOf(projects, &volume).size());
    if (shown.setParts > 0) {
        //: The set for a publisher as the name of its file; %1: the title of the book. In
        //: Polish: %1 – zestaw dla wydawnictwa
        shown.setTitle = BookExportCoordinator::tr("%1 – set for the publisher").arg(shown.title);
    }
}


using ExportRow = dialogs::ExportBookDialog::Row;

/// The icon of the node of section @p place in the Navigator
QString sectionIconId(core::BookPlace place) {
    switch (place) {
        case core::BookPlace::Front:
            return QStringLiteral("structure.frontmatter");
        case core::BookPlace::Back:
            return QStringLiteral("structure.backmatter");
        case core::BookPlace::Main:
        case core::BookPlace::Workshop:
            break;
    }
    return QStringLiteral("structure.body");
}

/// Add to @p rows the texts, the tables of contents and the groups of @p elements at depth
/// @p level, each group with the elements inside it after it
void addRowsOf(const QList<core::ProjectElement>& elements, int level, QList<ExportRow>& rows) {
    // The groups still to go through after the row of each, deepest last
    struct Pending {
        const QList<core::ProjectElement>* elements;
        qsizetype next;
        int level;
    };
    std::vector<Pending> pending{{.elements = &elements, .next = 0, .level = level}};
    while (!pending.empty()) {
        Pending& at = pending.back();
        if (at.next >= at.elements->size()) {
            pending.pop_back();
            continue;
        }
        const core::ProjectElement& element = at.elements->at(at.next++);
        const core::ElementForm form = core::ProjectManager::formOf(element);
        const bool text = form == core::ElementForm::Text && !element.file.isEmpty();
        const bool group = form == core::ElementForm::Group;
        const bool contents = core::ProjectManager::isContents(element);
        const bool spread = core::ProjectManager::isSpread(element);
        if (text || group || contents || spread) {
            rows.append(ExportRow{
                .id = element.id,
                .title = element.title,
                .status = text || spread ? element.status : QString(),
                .iconId =
                    NavigatorPanel::iconIdOf(core::ProjectManager::installedBookTypes(), element),
                .level = at.level,
                .leaf = !group});
        }
        if (group) {
            pending.push_back({.elements = &element.elements, .next = 0, .level = at.level + 1});
        }
    }
}


/// Without the sections and the groups that have no texts
void dropEmptyGroups(QList<ExportRow>& rows) {
    for (qsizetype i = rows.size() - 1; i >= 0; --i) {
        const bool emptyGroup =
            !rows[i].leaf && (i + 1 == rows.size() || rows[i + 1].level <= rows[i].level);
        if (emptyGroup) {
            rows.removeAt(i);
        }
    }
}

/// The texts of @p book with their sections and groups as the Navigator shows them, the rows
/// of the list of the window
QList<ExportRow> rowsOf(const core::ProjectBook& book) {
    QList<ExportRow> rows;
    const std::array<std::pair<const QList<core::ProjectElement>*, core::BookPlace>, 3> parts = {
        {{&book.frontElements, core::BookPlace::Front},
         {&book.mainElements, core::BookPlace::Main},
         {&book.backElements, core::BookPlace::Back}}};
    for (const auto& [elements, place] : parts) {
        if (elements->isEmpty()) {
            continue;
        }
        int level = 0;
        if (book.partsLayer) {
            rows.append(ExportRow{.id = QString(),
                                  .title = book.sectionName(place),
                                  .status = QString(),
                                  .iconId = sectionIconId(place),
                                  .level = 0,
                                  .leaf = false});
            level = 1;
        }
        addRowsOf(*elements, level, rows);
    }
    dropEmptyGroups(rows);
    return rows;
}

/// What the window says about @p volume of the open project: its data, its cover, its set
/// for a publisher, its texts, and the volumes of a series
dialogs::ExportBookDialog::Book bookOfVolume(const core::ProjectManager& projects,
                                             const core::ProjectBook& volume) {
    dialogs::ExportBookDialog::Book book;
    //: The title of a book without one in the windows of the export and of the print. In
    //: Polish: Książka
    book.title = volume.title.trimmed().isEmpty() ? BookExportCoordinator::tr("Book")
                                                  : volume.title;
    book.author = volume.author;
    book.language = volume.language.isEmpty() ? QString() : utils::languageName(volume.language);
    book.isbn = volume.isbn;
    book.publisher = volume.publisher;
    const CoverOfBook cover = coverOfBook(projects, volume);
    if (cover.design != nullptr) {
        book.coverTitle = cover.design->title;
        book.coverFile = projects.filePathOf(*cover.design);
    }
    if (cover.description != nullptr) {
        book.description = cover.description->description;
    }
    // Its set for a publisher (PublishingSetContents)
    addSetOf(projects, volume, book);
    book.rows = rowsOf(volume);
    // A series: its volumes in the list Volume
    if (projects.isSeries()) {
        const QList<core::ProjectBook>& volumes = projects.project()->books;
        for (qsizetype i = 0; i < volumes.size(); ++i) {
            book.volumes.append(
                {.id = volumes.at(i).id, .name = NavigatorPanel::volumeName(volumes.at(i), i)});
        }
        book.volume = volume.id;
    }
    return book;
}

/// The name of a print of @p content of @p book in the queue of the printer
QString printTitleOf(const dialogs::PrintBookDialog::Book& book,
                     dialogs::BookOutputDialog::Content content) {
    QString title = book.title;
    if (content == dialogs::BookOutputDialog::Content::Front || title.isEmpty()) {
        title = book.frontTitle;
    } else if (content == dialogs::BookOutputDialog::Content::Set) {
        title = book.setTitle;
    }
    return title.isEmpty() ? QStringLiteral("Kalahari") : title;
}

/// Print @p sides of @p pages of @p book as @p choice says, on its printer with the settings
/// of its driver (BookExportCoordinator::printOn()); false, with what went wrong in @p problem
/// and in the log, when it cannot
bool printBookPages(const dialogs::PrintBookDialog::Book& book,
                    const dialogs::PrintBookDialog::Choice& choice, const editor::BookPages& pages,
                    const std::vector<editor::SheetSide>& sides,
                    const std::function<bool(int printed)>& progress, QStringList* problem) {
    auto& logger = core::Logger::getInstance();
    // A printer gone since the window opened: not the default one instead
    const QPrinterInfo info = QPrinterInfo::printerInfo(choice.printer);
    if (info.isNull()) {
        problem->append(QStringLiteral("%1: the system has no such printer").arg(choice.printer));
        logger.error("Print: {}", problem->constLast().toStdString());
        return false;
    }
    // The settings of the driver, which outlive the printer that holds them
    printer_driver::PrintSettings driverSettings;
    QPrinter printer(info, QPrinter::HighResolution);
    if (driverSettings.apply(printer, choice)) {
        logger.info("Print: the settings of the driver of {}", choice.printer.toStdString());
    }
    printer.setDocName(printTitleOf(book, choice.content));
    const bool printed =
        BookExportCoordinator::printOn(printer, choice, pages, sides, progress, problem);
    if (printed) {
        logger.info("Print: {} sides of sheets to {}", sides.size(), choice.printer.toStdString());
        return true;
    }
    for (const QString& line : std::as_const(*problem)) {
        logger.error("Print: {}", line.toStdString());
    }
    return false;
}

}  // namespace

namespace book_export {

CoverOfBook coverOfBook(const core::ProjectManager& projects, const core::ProjectBook& volume) {
    CoverOfBook cover;
    const core::BookProject* project = projects.project();
    if (project == nullptr) {
        return cover;
    }
    int design = -1;
    int description = -1;
    for (const core::ProjectElement* element :
         core::VolumeMaterials::chosenForCover(*project, volume)) {
        if (const int rank = designRank(*project, *element);
            rank >= 0 && (design < 0 || rank < design)) {
            cover.design = element;
            design = rank;
        } else if (const int place = descriptionRank(*project, *element);
                   place >= 0 && (description < 0 || place < description)) {
            cover.description = element;
            description = place;
        }
    }
    return cover;
}

}  // namespace book_export

BookExportCoordinator::BookExportCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                             const WindowParts& parts, CurrentEditor currentEditor,
                                             const CaptionCoordinator* captions,
                                             const FootnoteCoordinator* footnotes, QObject* parent)
    : QObject(parent),
      m_book(book),
      m_commands(commands),
      m_centralTabs(parts.centralTabs),
      m_currentEditor(std::move(currentEditor)),
      m_captions(captions),
      m_footnotes(footnotes),
      m_window(parts.window) {}

void BookExportCoordinator::connectCommands() {
    for (const auto& [id, format] : {std::pair{DOCX_COMMAND, editor::ExportFormat::Docx},
                                     std::pair{PDF_COMMAND, editor::ExportFormat::Pdf},
                                     std::pair{MARKDOWN_COMMAND, editor::ExportFormat::Markdown},
                                     std::pair{EPUB_COMMAND, editor::ExportFormat::Epub}}) {
        if (Command* command = m_commands.getCommand(id)) {
            command->execute = [this, format = format]() { exportBook(format); };
            command->isEnabled = [this]() { return whyNotExport().isEmpty(); };
            command->disabledReason = [this]() { return whyNotExport(); };
        }
    }
    if (Command* command = m_commands.getCommand(PRINT_COMMAND)) {
        command->execute = [this]() { printBook(); };
        command->isEnabled = [this]() { return whyNotPrint().isEmpty(); };
        command->disabledReason = [this]() { return whyNotPrint(); };
    }
    updateCommands();
}

void BookExportCoordinator::updateCommands() {
    for (const char* id :
         {DOCX_COMMAND, PDF_COMMAND, MARKDOWN_COMMAND, EPUB_COMMAND, PRINT_COMMAND}) {
        m_commands.updateActionState(id);
    }
}

QString BookExportCoordinator::whyNotExport() const {
    const EditorPanel* front = m_currentEditor ? m_currentEditor() : nullptr;
    if (m_book.isProjectOpen() ||
        (front != nullptr && front->getBookEditor() != nullptr)) {
        return QString();
    }
    //: The tooltip of File > Export > DOCX, PDF, Markdown and EPUB while they are greyed out.
    //: In Polish: Otwórz książkę albo tekst, który chcesz wyeksportować
    return tr("Open a book or a text to export");
}

QString BookExportCoordinator::whyNotPrint() const {
    if (whyNotExport().isEmpty()) {
        return QString();
    }
    //: The tooltip of File > Print while it is greyed out. In Polish: Otwórz książkę albo
    //: tekst, który chcesz wydrukować
    return tr("Open a book or a text to print");
}

void BookExportCoordinator::exportBook(editor::ExportFormat format) {
    exportContent(format, std::nullopt);
}

void BookExportCoordinator::exportSet() {
    exportContent(editor::ExportFormat::Docx, dialogs::BookOutputDialog::Content::Set);
}

void BookExportCoordinator::exportContent(
    editor::ExportFormat format, std::optional<dialogs::BookOutputDialog::Content> content) {
    if (!whyNotExport().isEmpty()) {
        return;
    }
    dialogs::ExportBookDialog dialog(
        dialogBook(), format, ProgramFolders::startFolder(ProgramFolders::Operation::ExportBook),
        [this](const QString& path, const dialogs::ExportBookDialog::Choice& choice,
               const dialogs::ArchiveDialog::Progress& progress, editor::ExportResult* result,
               editor::ExportProblem* problem) {
            return writeExport(path, choice, progress, result, problem);
        },
        m_window);
    dialog.setVolumeBook([this](const QString& volumeId) { return dialogBook(volumeId); });
    // The content asked for; else the one the window chose
    dialog.setContent(content.value_or(dialog.layoutChoice().content));
    dialog.exec();
}

bool BookExportCoordinator::writeExport(const QString& path,
                                        const dialogs::ExportBookDialog::Choice& choice,
                                        const dialogs::ArchiveDialog::Progress& progress,
                                        editor::ExportResult* result,
                                        editor::ExportProblem* problem) {
    auto& logger = core::Logger::getInstance();
    bool written = false;
    if (const auto exporter = dialogs::ExportBookDialog::exporterOf(choice.formatId)) {
        // The plugin reads what the writer chose in the window (kalahari_api: the book given
        // to export_document())
        const core::PluginHost::ExportScope scope(pluginBookOf(bookExport(choice)));
        written = exportWithPlugin(*exporter, choice.formatId, path, progress, result, problem);
        if (written) {
            logger.info("Export: the plugin {} wrote {}", exporter->getPluginId(),
                        path.toStdString());
        }
    } else {
        const editor::BookExport book = bookExport(choice);
        written = writeFile(book, path, choice, progress, result, problem);
        if (written) {
            logger.info("Export: {} texts to {}", book.items.size(), path.toStdString());
        }
    }
    if (!written) {
        for (const QString& line : problem->lines) {
            logger.error("Export: {}", line.toStdString());
        }
    }
    return written;
}

bool BookExportCoordinator::writeFile(const editor::BookExport& book, const QString& path,
                                      const dialogs::ExportBookDialog::Choice& choice,
                                      const dialogs::ArchiveDialog::Progress& progress,
                                      editor::ExportResult* result,
                                      editor::ExportProblem* problem) {
    switch (choice.format) {
        case editor::ExportFormat::Docx:
            return editor::exportDocx(book, path, progress, result, problem);
        case editor::ExportFormat::Pdf:
            return editor::exportPdf(book, path, progress, result, problem);
        case editor::ExportFormat::Markdown:
            return editor::exportMarkdown(book, path, choice.imagesFolder, progress, result,
                                          problem);
        case editor::ExportFormat::Epub:
            // The book keeps the ISBN and the publisher of its e-book
            if (m_book.isProjectOpen() &&
                (choice.content == dialogs::ExportBookDialog::Content::Book ||
                 choice.content == dialogs::ExportBookDialog::Content::Chosen)) {
                m_book.setBookPublication(choice.isbn, choice.publisher, choice.volume);
            }
            return editor::exportEpub(book, path, progress, result, problem);
    }
    return false;  // A format the program does not write
}

void BookExportCoordinator::printSet() {
    printContent(dialogs::BookOutputDialog::Content::Set);
}

void BookExportCoordinator::printBook() {
    printContent(std::nullopt);
}

void BookExportCoordinator::printContent(
    std::optional<dialogs::BookOutputDialog::Content> content) {
    if (!whyNotPrint().isEmpty()) {
        return;
    }
    auto& logger = core::Logger::getInstance();
    const dialogs::PrintBookDialog::Book book = dialogBook();
    const QList<dialogs::PrintBookDialog::Printer> printers = systemPrinters();
    logger.info("Print: the system has {} printers", printers.size());
    dialogs::PrintBookDialog dialog(
        book, printers,
        [this](const dialogs::BookOutputDialog::Layout& layout) { return printedPages(layout); },
        [&book](const dialogs::PrintBookDialog::Choice& choice, const editor::BookPages& pages,
                const std::vector<editor::SheetSide>& sides,
                const std::function<bool(int printed)>& progress, QStringList* problem) {
            return printBookPages(book, choice, pages, sides, progress, problem);
        },
        {}, m_window);
    dialog.setVolumeBook([this](const QString& volumeId) { return dialogBook(volumeId); });
    // Printer Properties...: the window of the driver of the printer, where the system has one
    if (printer_driver::hasDriverWindow()) {
        dialog.setDriverWindow(&printer_driver::showDriverWindow);
    }
    if (content) {
        dialog.setContent(*content);
    }
    dialog.exec();
}

const core::ProjectBook* BookExportCoordinator::volumeOf(const QString& volumeId) const {
    if (!m_book.isProjectOpen()) {
        return nullptr;
    }
    const core::BookProject* project = m_book.project();
    const qsizetype index = volumeId.isEmpty() ? -1 : project->bookIndex(volumeId);
    return index >= 0 ? &project->books.at(index) : m_book.book();
}

const core::ProjectElement* BookExportCoordinator::frontSpread() const {
    const QWidget* front =
        m_centralTabs != nullptr ? DocumentWindows::of(*m_centralTabs).frontPage() : nullptr;
    if (front == nullptr) {
        return nullptr;
    }
    const QString elementId = front->property("elementId").toString();
    const core::ProjectElement* element =
        elementId.isEmpty() ? nullptr : m_book.findElement(elementId);
    return element != nullptr && core::ProjectManager::isSpread(*element) ? element : nullptr;
}

dialogs::ExportBookDialog::Book BookExportCoordinator::dialogBook(
    const QString& volumeId) const {
    const core::ProjectManager& projects = m_book;
    const core::ProjectBook* projectBook = volumeOf(volumeId);
    dialogs::ExportBookDialog::Book book =
        projectBook != nullptr ? bookOfVolume(projects, *projectBook)
                               : dialogs::ExportBookDialog::Book();

    // The text in front: of the book, or a file outside it; or a spread
    const EditorPanel* front = m_currentEditor ? m_currentEditor() : nullptr;
    if (const core::ProjectElement* spread = frontSpread()) {
        book.frontId = spread->id;
        book.frontTitle = spread->title;
    } else if (front != nullptr && front->getBookEditor() != nullptr) {
        const QString elementId = front->property("elementId").toString();
        const core::ProjectElement* element =
            elementId.isEmpty() ? nullptr : projects.findElement(elementId);
        if (element != nullptr) {
            book.frontId = elementId;
            book.frontTitle = element->title;
        } else {
            const QString path = front->property("standaloneFilePath").toString();
            const QString title = path.isEmpty() ? DocumentWindows::tabName(front)
                                                 : QFileInfo(path).completeBaseName();
            book.frontTitle = title.trimmed();
        }
    }
    return book;
}

bool BookExportCoordinator::exportWithPlugin(core::IExporter& exporter, const QString& formatId,
                                             const QString& path,
                                             const dialogs::ArchiveDialog::Progress& progress,
                                             editor::ExportResult* result,
                                             editor::ExportProblem* problem) {
    // The plugin writes the file as core::IExporter::exportDocument() says: the format and the
    // path; it has no progress of its own
    bool written = false;
    try {
        written = exporter.exportDocument(formatId.toStdString(), path.toStdString());
    } catch (const std::exception& error) {
        problem->lines << QStringLiteral("%1: %2").arg(
            QString::fromStdString(exporter.getPluginId()), QString::fromUtf8(error.what()));
    }
    if (!written) {
        problem->kind = editor::ExportProblem::Kind::Other;
        if (problem->lines.isEmpty()) {
            problem->lines << QStringLiteral("%1: the plugin did not write %2 in the format %3")
                                  .arg(QString::fromStdString(exporter.getPluginId()), path,
                                       formatId);
        }
        return false;
    }
    if (progress) {
        progress(dialogs::ArchiveDialog::PROGRESS_DONE);
    }
    result->file = path;
    return true;
}

editor::ExportPage BookExportCoordinator::pageOfSettings() {
    const auto& settings = core::SettingsManager::getInstance();
    editor::PageLayout layout;
    layout.pageSize = editor::PageLayout::pageSizeFromId(
        QString::fromStdString(settings.get<std::string>("editor.page.size")));
    layout.customWidth = settings.get<double>("editor.page.customWidth");
    layout.customHeight = settings.get<double>("editor.page.customHeight");
    const QSizeF size = layout.pageSizeMm();
    editor::ExportPage page;
    page.width = size.width();
    page.height = size.height();
    page.top = settings.get<double>("editor.margins.pageTop");
    page.bottom = settings.get<double>("editor.margins.pageBottom");
    page.left = settings.get<double>("editor.margins.pageLeft");
    page.right = settings.get<double>("editor.margins.pageRight");
    page.mirrored = settings.get<bool>("editor.margins.mirrorEnabled");
    page.inner = settings.get<double>("editor.margins.pageInner");
    page.outer = settings.get<double>("editor.margins.pageOuter");
    page.pageNumbers = settings.get<bool>("editor.page.showNumbers");
    return page;
}

dialogs::PrintBookDialog::LaidOut BookExportCoordinator::printedPages(
    const dialogs::BookOutputDialog::Layout& layout) const {
    dialogs::PrintBookDialog::LaidOut laidOut;
    auto printed = std::make_shared<PrintedBook>();
    printed->book = bookExport(layout);
    if (printed->book.items.empty()) {
        return laidOut;
    }
    // On paper: the links are their text
    printed->pages = std::make_unique<editor::BookPages>(printed->book,
                                                         editor::BookPages::Options{false});
    printed->pages->layOut();
    laidOut.pages = std::shared_ptr<const editor::BookPages>(printed, printed->pages.get());

    // The first page of a spread in front
    if (const core::ProjectElement* spread = frontSpread()) {
        laidOut.current = laidOut.pages->pageAt(spread->id, 0);
        return laidOut;
    }

    // The page of the cursor of the text in front: of the book, or the file outside it alone
    const EditorPanel* front = m_currentEditor ? m_currentEditor() : nullptr;
    const editor::BookEditor* editor = front != nullptr ? front->getBookEditor() : nullptr;
    if (editor == nullptr) {
        return laidOut;
    }
    QString elementId = front->property("elementId").toString();
    if (!elementId.isEmpty() && m_book.findElement(elementId) == nullptr) {
        elementId.clear();
    }
    if (elementId.isEmpty() && layout.content != dialogs::BookOutputDialog::Content::Front) {
        return laidOut;
    }
    const editor::CursorPosition cursor = editor->cursorPosition();
    const QTextDocument* document = editor->textDocument();
    const QTextBlock block =
        document != nullptr ? document->findBlockByNumber(cursor.paragraph) : QTextBlock();
    const int position = block.isValid() ? block.position() + cursor.offset : 0;
    laidOut.current = laidOut.pages->pageAt(elementId, position);
    return laidOut;
}

QList<dialogs::PrintBookDialog::Printer> BookExportCoordinator::systemPrinters() {
    QList<dialogs::PrintBookDialog::Printer> printers;
    const QString defaultName = QPrinterInfo::defaultPrinterName();
    for (const QPrinterInfo& info : QPrinterInfo::availablePrinters()) {
        dialogs::PrintBookDialog::Printer printer;
        printer.name = info.printerName();
        printer.isDefault = info.isDefault() || printer.name == defaultName;
        printer.state = stateOf(info.state());
        printer.color = info.supportedColorModes().contains(QPrinter::Color);
        const QList<QPrinter::DuplexMode> duplex = info.supportedDuplexModes();
        printer.duplex = duplex.contains(QPrinter::DuplexLongSide) ||
                         duplex.contains(QPrinter::DuplexShortSide) ||
                         duplex.contains(QPrinter::DuplexAuto);
        printer.papers = info.supportedPageSizes();
        printer.paper = info.defaultPageSize();
        // A printer that names no paper: its own, else A4
        if (!printer.paper.isValid()) {
            printer.paper = printer.papers.isEmpty() ? QPageSize(QPageSize::A4)
                                                     : printer.papers.constFirst();
        }
        if (printer.papers.isEmpty()) {
            printer.papers.append(printer.paper);
        }
        // Where it does not print: its minimum margins on the paper as it lies
        printer.margins = [name = printer.name](const QPageSize& paper, bool sideways) {
            const QPrinterInfo current = QPrinterInfo::printerInfo(name);
            if (current.isNull()) {
                return QMarginsF();
            }
            QPrinter device(current, QPrinter::HighResolution);
            setPaper(device, paper, sideways);
            QPageLayout layout = device.pageLayout();
            layout.setUnits(QPageLayout::Point);
            return layout.minimumMargins();
        };
        // Its paper sources and qualities, where the system lists them
        printer_driver::addSourcesAndQualities(printer);
        printers.append(std::move(printer));
    }
    return printers;
}

bool BookExportCoordinator::printOn(QPrinter& printer,
                                    const dialogs::PrintBookDialog::Choice& choice,
                                    const editor::BookPages& pages,
                                    const std::vector<editor::SheetSide>& sides,
                                    const std::function<bool(int printed)>& progress,
                                    QStringList* problem) {
    if (!printer.isValid()) {
        problem->append(QStringLiteral("%1: the printer is not valid").arg(choice.printer));
        return false;
    }
    setPaper(printer, choice.paper.isValid() ? choice.paper : printer.pageLayout().pageSize(),
             editor::sheetSideways(choice.sheet, pages.pageSize()));
    printer.setDuplex(duplexModeOf(choice.duplex));
    printer.setColorMode(choice.color ? QPrinter::Color : QPrinter::GrayScale);
    // The copies are the sides the window gives, in the order it chose
    printer.setCopyCount(1);
    printer.setCollateCopies(false);
    if (!editor::printSheetSides(&printer, pages, sides, choice.sheet, progress)) {
        problem->append(printer.printerState() == QPrinter::Aborted
                            ? QStringLiteral("%1: the print was stopped").arg(printer.printerName())
                            : QStringLiteral("%1: the printer cannot print")
                                  .arg(printer.printerName()));
        return false;
    }
    return true;
}

QHash<QString, const editor::BookEditor*> BookExportCoordinator::openEditors() const {
    QHash<QString, const editor::BookEditor*> editors;
    if (m_centralTabs == nullptr) {
        return editors;
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        const auto* panel = qobject_cast<EditorPanel*>(page);
        if (panel == nullptr || panel->getBookEditor() == nullptr) {
            continue;
        }
        const QString elementId = panel->property("elementId").toString();
        if (!elementId.isEmpty()) {
            editors.insert(elementId, panel->getBookEditor());
        }
    }
    return editors;
}

}  // namespace kalahari::gui
