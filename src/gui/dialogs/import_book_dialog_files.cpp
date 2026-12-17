// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_files.cpp
/// @brief The tab File of ImportBookDialog: the format, the list of the files, their encoding,
/// how they are read and chosen in the system window

#include "kalahari/core/art_provider.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/editor/scrivener_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/detail/import_book_dialog_internal.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace kalahari::gui::dialogs {

using import_book::newButton;
using import_book::newLine;
using import_book::newTab;
using import_book::PLUGIN_ROLE;
using import_book::stretchRow;

namespace {

constexpr int PATH_ROLE = Qt::UserRole;  ///< The path of a row of the list of the files
/// Rows the list of the files shows at most (the others scroll in it): the window with the
/// result of the import fits 1366x768 at 150%
constexpr int FILE_ROWS = 3;
/// Lines of the preview of the start of a file
constexpr int PREVIEW_LINES = 2;

/// Whether the program reads the files of @p format as text of its own: in an encoding, with a
/// preview of their start
bool isText(ImportFormat format) {
    return format == ImportFormat::Markdown || format == ImportFormat::PlainText;
}

/// The name of an encoding in the list
QString encodingName(editor::TextEncoding encoding) {
    switch (encoding) {
        case editor::TextEncoding::Utf8:
            return QStringLiteral("UTF-8");
        case editor::TextEncoding::Utf16:
            return QStringLiteral("UTF-16");
        case editor::TextEncoding::Windows1250:
            //: An encoding of plain text. In Polish: Windows-1250 (środkowoeuropejskie)
            return ImportBookDialog::tr("Windows-1250 (Central European)");
        case editor::TextEncoding::Iso8859_2:
            return QStringLiteral("ISO 8859-2 (Latin-2)");
    }
    return QStringLiteral("UTF-8");
}

/// The encoding the start of @p file has; the one it was read in when it cannot be opened again
editor::TextEncoding detectedEncoding(const ImportFile& file) {
    QFile source(file.path);
    return source.open(QIODevice::ReadOnly) ? editor::detectTextEncoding(source.readAll())
                                            : file.encoding;
}

/// Why @p file, which could not be read, could not, in a sentence of the window
QString fileProblem(const ImportFile& file) {
    const QString name = QFileInfo(file.path).fileName();
    switch (file.problem.kind) {
        case editor::ImportProblem::Kind::NotDocx:
            //: %1: the name of the file. In Polish: Plik „%1” nie jest dokumentem Worda
            //: (DOCX).
            return ImportBookDialog::tr("The file \"%1\" is not a Word document (DOCX).").arg(name);
        case editor::ImportProblem::Kind::NotScrivener:
            //: %1: the name of the folder or the file. In Polish: „%1” nie jest
            //: projektem Scrivenera: nie ma w nim pliku .scrivx.
            return ImportBookDialog::tr(
                       "\"%1\" is not a Scrivener project: it has no .scrivx file.")
                .arg(name);
        case editor::ImportProblem::Kind::Damaged:
            //: %1: the name of the file. In Polish: Części pliku „%1” nie można
            //: odczytać: plik jest uszkodzony.
            return ImportBookDialog::tr(
                       "A part of the file \"%1\" cannot be read: the file is damaged.")
                .arg(name);
        case editor::ImportProblem::Kind::Plugin:
            //: %1: the name of the file; what the plugin said follows under Details.
            //: In Polish: Wtyczka nie odczytała pliku „%1”.
            return ImportBookDialog::tr("The plugin could not read the file \"%1\".").arg(name);
        case editor::ImportProblem::Kind::None:
        case editor::ImportProblem::Kind::CannotOpen:
            break;
    }
    //: %1: the name of the file. In Polish: Nie można otworzyć pliku „%1”.
    return ImportBookDialog::tr("The file \"%1\" cannot be opened.").arg(name);
}

/// The project of Scrivener in the folder of @p path, or @p path itself, and the folder the
/// project's folder is in
std::pair<QString, QString> projectAndFolder(const QString& path) {
    const QString project = editor::scrivenerProjectFile(path);
    const QString file = project.isEmpty() ? path : project;
    QDir folder = QFileInfo(file).absoluteDir();
    if (folder.dirName().endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive)) {
        folder.cdUp();
    }
    return {file, folder.absolutePath()};
}

}  // namespace

void ImportBookDialog::buildFileTab() {
    // The files: their format, the list, the encoding and what is in them
    //: A tab of the window of the import: the format and the files. In Polish: &Plik
    QGridLayout* file = newTab(m_tabs, tr("&File"));
    QWidget* filePage = file->parentWidget();
    m_formatBox = new QComboBox(filePage);
    //: A format of the window of the import. In Polish: Dokument Worda (.docx)
    m_formatBox->addItem(tr("Word document (.docx)"), static_cast<int>(ImportFormat::Docx));
    //: A format of the window of the import. In Polish: Markdown (.md)
    m_formatBox->addItem(tr("Markdown (.md)"), static_cast<int>(ImportFormat::Markdown));
    //: A format of the window of the import. In Polish: Zwykły tekst (.txt)
    m_formatBox->addItem(tr("Plain text (.txt)"), static_cast<int>(ImportFormat::PlainText));
    //: A format of the window of the import. In Polish: Projekt Scrivenera (.scrivx)
    m_formatBox->addItem(tr("Scrivener project (.scrivx)"),
                         static_cast<int>(ImportFormat::Scrivener));
    for (const PluginImportFormat& each : pluginImportFormats()) {
        //: A format of a plugin in the list of the formats; %1: its name, %2: the extensions of
        //: its files. In Polish: %1 (%2) – wtyczka
        m_formatBox->addItem(tr("%1 (%2) – plugin")
                                 .arg(each.name, each.extensions.join(QStringLiteral(", "))),
                             static_cast<int>(ImportFormat::Plugin));
        m_formatBox->setItemData(m_formatBox->count() - 1, each.id, PLUGIN_ROLE);
    }
    m_formatBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    //: In Polish: F&ormat:
    addRow(file, tr("F&ormat:"), newLine(filePage, {m_formatBox}))->setBuddy(m_formatBox);

    auto* files = new QWidget(filePage);
    auto* filesLayout = new QGridLayout(files);
    filesLayout->setContentsMargins(0, 0, 0, 0);
    filesLayout->setColumnStretch(0, 1);
    m_fileList = new RowList(files);
    m_fileList->setColumnCount(2);
    m_fileList->setHeaderHidden(true);
    m_fileList->setRootIsDecorated(false);
    m_fileList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_fileList->header()->setStretchLastSection(false);
    m_fileList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_fileList->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    //: The name of the list of the files for screen readers. In Polish: Pliki importu
    m_fileList->setAccessibleName(tr("Files of the import"));
    m_fileList->setRows(FILE_ROWS);
    filesLayout->addWidget(m_fileList, 0, 0, 3, 1);
    filesLayout->setRowStretch(2, 1);
    auto* fileButtons = new QGridLayout();
    m_addButton = newButton(QString(), files);  // its text follows the format (showFileFormat)
    //: Moves the file up in the list. In Polish: W &górę
    m_upButton = newButton(tr("Move &Up"), files);
    //: Moves the file down in the list. In Polish: &W dół
    m_downButton = newButton(tr("Move Do&wn"), files);
    //: Takes the file out of the list of the import. In Polish: &Usuń z listy
    m_removeButton = newButton(tr("&Remove from List"), files);
    fileButtons->addWidget(m_addButton, 0, 0);
    fileButtons->addWidget(m_removeButton, 0, 1);
    fileButtons->addWidget(m_upButton, 1, 0);
    fileButtons->addWidget(m_downButton, 1, 1);
    filesLayout->addLayout(fileButtons, 0, 1);
    m_orderRemark =
        newRemark(files,
                  //: Beside the list of the files. In Polish: Kolejność plików to kolejność
                  //: tekstów w książce, z liczbami po kolei („Rozdział 2” przed „Rozdział 10”).
                  tr("The order of the files is the order of the texts in the book, the numbers in "
                     "order (\"Chapter 2\" before \"Chapter 10\")."));
    filesLayout->addWidget(m_orderRemark, 1, 1);
    m_filesLabel = addRow(file, QString(), files);  // its text follows the format
    m_filesLabel->setBuddy(m_fileList);
    const int filesRow = file->rowCount() - 1;
    m_filesNote = addNote(file);

    m_encodingBox = new QComboBox(filePage);
    m_encodingBox->addItem(QString(), -1);  // detected: its text follows the file
    for (const editor::TextEncoding encoding :
         {editor::TextEncoding::Utf8, editor::TextEncoding::Utf16,
          editor::TextEncoding::Windows1250, editor::TextEncoding::Iso8859_2}) {
        m_encodingBox->addItem(encodingName(encoding), static_cast<int>(encoding));
    }
    m_encodingBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    //: In Polish: &Kodowanie:
    addRow(file, tr("E&ncoding:"), newLine(filePage, {m_encodingBox}))->setBuddy(m_encodingBox);
    m_previewLabel = newRemark(filePage, QString());
    m_previewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    file->addWidget(m_previewLabel, file->rowCount(), 1);
    m_contentsLabel = new QLabel(filePage);
    m_contentsLabel->setTextFormat(Qt::PlainText);
    m_contentsLabel->setWordWrap(true);
    m_contentsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    //: In Polish: W pliku:
    addRow(file, tr("In the file:"), m_contentsLabel);
    stretchRow(file, filesRow);
    connect(m_addButton, &QPushButton::clicked, this, &ImportBookDialog::browseFiles);
}

void ImportBookDialog::connectFileFields() {
    connect(m_upButton, &QPushButton::clicked, this, [this]() { moveFile(-1); });
    connect(m_downButton, &QPushButton::clicked, this, [this]() { moveFile(1); });
    connect(m_removeButton, &QPushButton::clicked, this, &ImportBookDialog::removeFile);
    connect(m_fileList, &QTreeWidget::currentItemChanged, this, &ImportBookDialog::updateFields);
    connect(m_encodingBox, &QComboBox::currentIndexChanged, this, &ImportBookDialog::readAgain);
}

void ImportBookDialog::showFileFormat(ImportFormat now) {
    const bool ownText = isText(now);
    setRowVisible(m_encodingBox, ownText);
    m_encodingBox->parentWidget()->setVisible(ownText);
    m_previewLabel->setVisible(ownText && !m_previewLabel->text().isEmpty());
    // A project of Scrivener is one file: chosen again, not added to
    const bool project = now == ImportFormat::Scrivener;
    if (project) {
        //: The label of the project of Scrivener in the window of the import. In Polish:
        //: Pro&jekt:
        m_filesLabel->setText(tr("Pro&ject:"));
        //: Chooses another project of Scrivener. In Polish: Wy&bierz…
        m_addButton->setText(tr("C&hoose..."));
    } else {
        //: In Polish: Pl&iki:
        m_filesLabel->setText(tr("F&iles:"));
        //: Adds files to the list of the import. In Polish: Dod&aj…
        m_addButton->setText(tr("&Add..."));
    }
    for (QWidget* widget : {static_cast<QWidget*>(m_upButton),
                            static_cast<QWidget*>(m_downButton),
                            static_cast<QWidget*>(m_removeButton),
                            static_cast<QWidget*>(m_orderRemark)}) {
        widget->setVisible(!project);
    }
}

void ImportBookDialog::showFileButtons() {
    const int current = m_fileList->indexOfTopLevelItem(m_fileList->currentItem());
    m_upButton->setEnabled(current > 0);
    m_downButton->setEnabled(current >= 0 && current + 1 < m_fileList->topLevelItemCount());
    m_removeButton->setEnabled(current >= 0);
}

void ImportBookDialog::setFiles(const QStringList& paths) {
    m_suggestSplit = true;
    m_files.clear();
    for (const QString& path : sortedByName(paths)) {
        ImportFile file;
        file.path = QFileInfo(path).absoluteFilePath();
        if (std::ranges::none_of(
                m_files, [&file](const ImportFile& each) { return each.path == file.path; })) {
            m_files.push_back(file);
        }
    }
    readFiles();
}

void ImportBookDialog::addFiles(const QStringList& paths) {
    QStringList all;
    for (const ImportFile& file : m_files) {
        all << file.path;
    }
    m_suggestSplit = true;
    // The new files in the order of the names, after those of the list in their order
    for (const QString& path : sortedByName(paths)) {
        const QString absolute = QFileInfo(path).absoluteFilePath();
        if (!all.contains(absolute)) {
            ImportFile file;
            file.path = absolute;
            m_files.push_back(file);
            all << absolute;
        }
    }
    dropFailure();
    readFiles();
}

void ImportBookDialog::moveFile(int step) {
    const int row = m_fileList->indexOfTopLevelItem(m_fileList->currentItem());
    const int to = row + step;
    if (row < 0 || to < 0 || std::cmp_greater_equal(to, m_files.size())) {
        return;
    }
    std::swap(m_files[static_cast<size_t>(row)], m_files[static_cast<size_t>(to)]);
    dropFailure();
    showFiles();
    m_fileList->setCurrentItem(m_fileList->topLevelItem(to));
    splitFiles();
}

void ImportBookDialog::removeFile() {
    const int row = m_fileList->indexOfTopLevelItem(m_fileList->currentItem());
    if (row < 0 || std::cmp_greater_equal(row, m_files.size())) {
        return;
    }
    m_files.erase(m_files.begin() + row);
    dropFailure();
    showFiles();
    if (m_fileList->topLevelItemCount() > 0) {
        m_fileList->setCurrentItem(
            m_fileList->topLevelItem(std::min(row, m_fileList->topLevelItemCount() - 1)));
    }
    splitFiles();
    showStyles();
    showExtras();
}

void ImportBookDialog::readAgain() {
    if (!m_filling) {
        dropFailure();
        readFiles();
    }
}

void ImportBookDialog::readFiles() {
    const ImportReading how = reading();
    for (ImportFile& file : m_files) {
        file = readImportFile(file.path, how);
    }

    // The encoding found in the first file, in the first item of the list
    const ImportFile* first = m_files.empty() || !m_files.front().isRead() ? nullptr
                                                                           : &m_files.front();
    if (first != nullptr && isText(how.format)) {
        //: The first encoding of the list; %1: the encoding found in the file. In Polish: Wykryj
        //: samo (wykryto: %1)
        m_encodingBox->setItemText(
            0, tr("Detect (found: %1)").arg(encodingName(detectedEncoding(*first))));
    } else {
        //: The first encoding of the list. In Polish: Wykryj samo
        m_encodingBox->setItemText(0, tr("Detect"));
    }
    if (how.format == ImportFormat::PlainText && first != nullptr) {
        showParagraphsFound(*first);
    }
    showFiles();
    splitFiles();
    showStyles();
    showExtras();
}

void ImportBookDialog::showFiles() {
    m_fileList->clear();
    QStringList problems;
    QStringList details;
    for (const ImportFile& file : m_files) {
        auto* item = new QTreeWidgetItem(m_fileList);
        item->setText(0, QFileInfo(file.path).fileName());
        item->setToolTip(0, QDir::toNativeSeparators(file.path));
        item->setData(0, PATH_ROLE, file.path);
        if (file.isRead()) {
            item->setForeground(1, m_fileList->palette().brush(QPalette::PlaceholderText));
            item->setText(1, isText(format()) ? encodingName(file.encoding) : QString());
            continue;
        }
        item->setIcon(0, core::ArtProvider::getInstance().getIcon(QStringLiteral("common.warning"),
                                                                  core::IconContext::TreeView));
        //: Beside a file that could not be read. In Polish: nie można odczytać
        item->setText(1, tr("cannot be read"));
        problems << fileProblem(file);
        if (!file.problem.detail.isEmpty()) {
            details << file.problem.detail;
        }
    }
    if (m_fileList->currentItem() == nullptr && m_fileList->topLevelItemCount() > 0) {
        m_fileList->setCurrentItem(m_fileList->topLevelItem(0));
    }
    showNote(m_filesNote, problems.join(QLatin1Char('\n')), QStringLiteral("common.warning"));
    setFieldProblem(problems.join(QLatin1Char('\n')), details);

    // The start of the first file, to see whether its letters are right
    const ImportFile* first = m_files.empty() || !m_files.front().isRead() ? nullptr
                                                                           : &m_files.front();
    const bool ownText = isText(format());
    m_previewLabel->setText(first != nullptr && ownText
                                ? textPreview(first->path, first->encoding, PREVIEW_LINES)
                                : QString());
    m_previewLabel->setVisible(ownText && !m_previewLabel->text().isEmpty());
    m_contentsLabel->setText(filesContents());
    suggestNewBook(first);
    updateFields();
}

void ImportBookDialog::browseFiles() {
    const QString start = m_files.empty()
                              ? ProgramFolders::startFolder(ProgramFolders::Operation::ImportText)
                              : QFileInfo(m_files.back().path).absolutePath();
    if (format() == ImportFormat::Scrivener) {
        browseProject(start);
        return;
    }
    QStringList patterns;
    for (const QString& extension : importExtensions(format(), pluginFormat())) {
        patterns << QLatin1Char('*') + extension;
    }
    //: The title of the system window that chooses the files of the import. In Polish: Pliki
    //: do importu
    const QStringList chosen = QFileDialog::getOpenFileNames(
        this, tr("Files to Import"), start,
        QStringLiteral("%1 (%2)").arg(m_formatBox->currentText(), patterns.join(QLatin1Char(' '))));
    if (!chosen.isEmpty()) {
        ProgramFolders::remember(ProgramFolders::Operation::ImportText,
                                 QFileInfo(chosen.front()).absolutePath());
        addFiles(chosen);
    }
}

void ImportBookDialog::browseProject(const QString& start) {
    // One project: its file in its folder, or the folder as a package on macOS
    QDir beside(start);
    if (beside.dirName().endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive)) {
        beside.cdUp();
    }
    //: The title of the system window of File > Import > Scrivener Project. In Polish:
    //: Projekt Scrivenera do importu
    const QString chosen = QFileDialog::getOpenFileName(
        this, tr("Scrivener Project to Import"), beside.absolutePath(),
        QStringLiteral("%1 (*.scrivx *.scriv)").arg(m_formatBox->currentText()));
    if (chosen.isEmpty()) {
        return;
    }
    const auto [project, folder] = projectAndFolder(chosen);
    ProgramFolders::remember(ProgramFolders::Operation::ImportText, folder);
    dropFailure();
    setFiles({project});
}

QTreeWidget* ImportBookDialog::fileList() const {
    return m_fileList;
}

QString ImportBookDialog::previewText() const {
    return m_previewLabel->isHidden() ? QString() : m_previewLabel->text();
}

QString ImportBookDialog::contentsText() const {
    return m_contentsLabel->text();
}

}  // namespace kalahari::gui::dialogs
