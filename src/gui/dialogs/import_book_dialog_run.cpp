// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_run.cpp
/// @brief The import of ImportBookDialog: the download of the images of Internet addresses, the
/// work, its result with what the import left out, and Undo Import

#include "kalahari/editor/book_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/archive_dialogs.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"
#include "kalahari/gui/material_downloader.h"

#include <QCheckBox>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QMap>
#include <QProgressBar>
#include <QPushButton>
#include <QUrl>

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace kalahari::gui::dialogs {

namespace {

/// The whole of the progress, in percent
constexpr int WHOLE = 100;
/// The share of the progress of an import that the download of the images of Internet
/// addresses takes, in percent; the texts take the rest
constexpr int DOWNLOAD_SHARE = 30;

/// The images of Internet addresses of files: each address once, with the file and the image of
/// each of its places
struct WebImages {
    QList<QUrl> addresses;  ///< The addresses
    /// By address: the indexes of the file and of the image of each of its places
    std::vector<std::vector<std::pair<size_t, size_t>>> places;
};

WebImages webImagesOf(const std::vector<ImportFile>& files) {
    WebImages web;
    for (size_t file = 0; file < files.size(); ++file) {
        if (!files[file].isRead()) {
            continue;
        }
        const std::vector<editor::ImportImage>& images = files[file].document->images;
        for (size_t image = 0; image < images.size(); ++image) {
            if (!images[image].web) {
                continue;
            }
            const QUrl url(images[image].address);
            qsizetype index = web.addresses.indexOf(url);
            if (index < 0) {
                index = web.addresses.size();
                web.addresses << url;
                web.places.emplace_back();
            }
            web.places[static_cast<size_t>(index)].emplace_back(file, image);
        }
    }
    return web;
}

/// What the download of the images of Internet addresses brought
struct Downloaded {
    /// By file: the copy of its document with the images that came; null: none of its came
    std::vector<std::shared_ptr<editor::ImportDocument>> copies;
    std::vector<QString> failures;  ///< By address: why it did not come; empty: it came
};

/// The image of @p result in the copies of the documents of @p files that have its address, or
/// why it did not come
void take(const MaterialDownloader::Result& result, const WebImages& web,
          const std::vector<ImportFile>& files, Downloaded& downloaded) {
    const auto index = static_cast<size_t>(result.elementId.toInt());
    if (!result.error.isEmpty()) {
        downloaded.failures[index] = result.error;
        return;
    }
    for (const auto& [file, image] : web.places[index]) {
        std::shared_ptr<editor::ImportDocument>& copy = downloaded.copies[file];
        if (!copy) {
            copy = std::make_shared<editor::ImportDocument>(*files[file].document);
        }
        editor::ImportImage& target = copy->images[image];
        target.data = result.data;
        target.fileName = result.fileName;
        target.web = false;
    }
}

/// The lines of the addresses of @p web that did not come, each with why
QStringList failureLines(const WebImages& web, const std::vector<QString>& failures) {
    QStringList lines;
    for (size_t index = 0; index < failures.size(); ++index) {
        if (failures[index].isEmpty()) {
            continue;
        }
        //: A line of the images that could not be downloaded; %1: the address, %2: why.
        //: In Polish: – %1: %2
        const QUrl& address = web.addresses[static_cast<qsizetype>(index)];
        lines << ImportBookDialog::tr("– %1: %2").arg(address.toString(), failures[index]);
    }
    return lines;
}

/// Download the images of Internet addresses of @p files into copies of their documents, each
/// address once and all of them at a time, with @p progress from 0 to WHOLE
/// @return The addresses that did not come, each with why, as the result of the import lists
///         them
QStringList downloadWebImages(std::vector<ImportFile>& files,
                              const ArchiveDialog::Progress& progress) {
    const WebImages web = webImagesOf(files);
    const auto total = static_cast<int>(web.addresses.size());
    if (total == 0) {
        return {};
    }
    Downloaded downloaded{.copies = std::vector<std::shared_ptr<editor::ImportDocument>>(
                              files.size()),
                          .failures = std::vector<QString>(web.addresses.size())};
    MaterialDownloader downloader;
    QEventLoop loop;
    int done = 0;
    QObject::connect(&downloader, &MaterialDownloader::finished, &loop,
                     [&files, &web, &downloaded, &done, &loop, &progress,
                      total](const MaterialDownloader::Result& result) {
                         take(result, web, files, downloaded);
                         ++done;
                         if (done == total) {
                             loop.quit();
                         }
                         progress(done * WHOLE / total);
                     });
    for (int index = 0; index < total; ++index) {
        downloader.fetchPicture(QString::number(index), web.addresses[index]);
    }
    // The window waits, as for the progress of the texts: reject() waits for the work
    if (done < total) {
        loop.exec();
    }
    for (size_t file = 0; file < files.size(); ++file) {
        if (downloaded.copies[file]) {
            files[file].document = downloaded.copies[file];
        }
    }
    return failureLines(web, downloaded.failures);
}

/// The line of the result of the import that says it left out @p count of @p omission
QString omissionLine(editor::ImportOmission omission, int count) {
    switch (omission) {
        case editor::ImportOmission::TextBox:
            //: What the import left out. In Polish: – pola tekstowe (%n): ich tekst jest za
            //: akapitem, w którym były
            return ImportBookDialog::tr("– text boxes (%n): their text is after their paragraph",
                                        nullptr, count);
        case editor::ImportOmission::Shape:
            //: In Polish: – kształty (%n)
            return ImportBookDialog::tr("– shapes (%n)", nullptr, count);
        case editor::ImportOmission::Chart:
            //: In Polish: – wykresy i diagramy (%n)
            return ImportBookDialog::tr("– charts and diagrams (%n)", nullptr, count);
        case editor::ImportOmission::Equation:
            //: In Polish: – równania (%n)
            return ImportBookDialog::tr("– equations (%n)", nullptr, count);
        case editor::ImportOmission::Object:
            //: In Polish: – osadzone obiekty (%n)
            return ImportBookDialog::tr("– embedded objects (%n)", nullptr, count);
        case editor::ImportOmission::HeaderFooter:
            //: In Polish: – nagłówki i stopki stron
            return ImportBookDialog::tr("– the headers and footers of the pages");
        case editor::ImportOmission::TableOfContents:
            //: In Polish: – spis treści Worda: książka ma własny
            return ImportBookDialog::tr("– the table of contents of Word: the book has its own");
        case editor::ImportOmission::Image:
            //: In Polish: – obrazy w formatach, których program nie odczytuje (EMF, WMF,
            //: TIFF) (%n)
            return ImportBookDialog::tr(
                "– images in formats the program does not read (EMF, WMF, TIFF) (%n)", nullptr,
                count);
        case editor::ImportOmission::Html:
            break;
    }
    //: In Polish: – znaczniki HTML (%n)
    return ImportBookDialog::tr("– HTML tags (%n)", nullptr, count);
}

/// The lines of what the documents of @p files had that the import left out
QStringList omissionLines(const std::vector<ImportFile>& files) {
    QMap<editor::ImportOmission, int> omissions;
    for (const ImportFile& file : files) {
        if (!file.isRead()) {
            continue;
        }
        for (const auto& [omission, count] : file.document->omissions.asKeyValueRange()) {
            omissions[omission] += count;
        }
    }
    QStringList lines;
    for (const auto& [omission, count] : omissions.asKeyValueRange()) {
        lines << omissionLine(omission, count);
    }
    return lines;
}

/// The lines of what the import of the project of Scrivener of @p files left out, with the
/// materials of @p outcome it could not add
QStringList projectOmissions(const std::vector<ImportFile>& files,
                             const ImportBookDialog::Outcome& outcome) {
    QStringList lines;
    for (const ImportFile& file : files) {
        if (!file.isRead() || !file.project) {
            continue;
        }
        const ImportProject& project = *file.project;
        if (project.trash > 0) {
            //: What the import of a project of Scrivener left out. In Polish: – dokumenty
            //: z Kosza (%n)
            lines << ImportBookDialog::tr("– the documents of the Trash (%n)", nullptr,
                                          project.trash);
        }
        if (project.excluded > 0) {
            //: In Polish: – dokumenty bez „Include in Compile” (%n)
            lines << ImportBookDialog::tr("– the documents without \"Include in Compile\" (%n)",
                                          nullptr, project.excluded);
        }
        if (project.sceneSnapshots > 0) {
            //: The snapshots of the scenes, which are no versions of a whole text. In Polish:
            //: – migawki scen (%n): nie są wersjami całego tekstu
            lines << ImportBookDialog::tr(
                "– the snapshots of scenes (%n): they are no versions of a whole text", nullptr,
                project.sceneSnapshots);
        }
    }
    if (outcome.lostMaterials > 0) {
        //: The materials of "Research" that could not be added; the log says why. In Polish:
        //: – materiały z „Research”, których nie udało się dodać (%n); dlaczego, mówi dziennik
        lines << ImportBookDialog::tr(
            "– the materials of \"Research\" that could not be added (%n); the log says "
            "why",
            nullptr, outcome.lostMaterials);
    }
    return lines;
}

/// What else @p outcome added to the book: its images, styles, versions and materials, in
/// sentences after the first one of the result
QString addedSentences(const ImportBookDialog::Outcome& outcome) {
    QString text;
    if (outcome.images > 0) {
        //: After the result of the import. In Polish: Obrazy (%n) są w obrazach książki.
        text += QLatin1Char(' ') + ImportBookDialog::tr(
                                       "The images (%n) are in the images of the book.", nullptr,
                                       outcome.images);
    }
    if (outcome.styles > 0) {
        //: After the result of the import. In Polish: Książka ma nowe style (%n).
        text += QLatin1Char(' ') +
                ImportBookDialog::tr("The book has new styles (%n).", nullptr, outcome.styles);
    }
    if (outcome.versions > 0) {
        //: After the result of the import of a project of Scrivener. In Polish: Migawki są
        //: wersjami tekstów (%n).
        text += QLatin1Char(' ') + ImportBookDialog::tr(
                                       "The snapshots are versions of the texts (%n).", nullptr,
                                       outcome.versions);
    }
    if (outcome.materials > 0) {
        //: After the result of the import of a project of Scrivener. In Polish: Warsztat ma
        //: materiały z „Research” (%n).
        text += QLatin1Char(' ') +
                ImportBookDialog::tr("The Workshop has the materials of \"Research\" (%n).",
                                     nullptr, outcome.materials);
    }
    return text;
}

}  // namespace

void ImportBookDialog::buildResultLinks() {
    // The result: the texts in the Navigator, the first one open, and Undo Import
    //: A link under the result of the import. In Polish: Pokaż w Nawigatorze
    m_showInNavigatorLink = addResultLink(tr("Show in Navigator"),
                                          tr("Show the imported texts in the Navigator"));
    //: A link under the result of the import. In Polish: Otwórz pierwszy tekst
    m_openTextLink = addResultLink(tr("Open First Text"), tr("Open the first imported text"));
    //: A link under the result of the import. In Polish: Cofnij import
    m_undoLink = addResultLink(
        tr("Undo Import"),
        //: The tooltip of Undo Import. In Polish: Usuń z książki
        //: wszystko, co import dodał, także nowe style
        tr("Take out of the book everything the import added, also the new styles"));
    connect(m_showInNavigatorLink, &QLabel::linkActivated, this, [this]() {
        if (m_actions.showInNavigator) {
            m_actions.showInNavigator(m_outcome);
        }
        ArchiveDialog::accept();  // done: the window closes
    });
    connect(m_openTextLink, &QLabel::linkActivated, this, [this]() {
        if (m_actions.openFirstText) {
            m_actions.openFirstText(m_outcome);
        }
        ArchiveDialog::accept();  // done: the window closes
    });
    connect(m_undoLink, &QLabel::linkActivated, this, &ImportBookDialog::undoImport);
}

void ImportBookDialog::run() {
    if (!acceptButton()->isEnabled() || !m_actions.import) {
        return;
    }
    rememberChoices();
    startWork();
    Outcome outcome;
    QString problem;
    QStringList details;
    const Choice now = choice();
    // The images of Internet addresses first, on the writer's wish: the texts get the copies of
    // the documents with them, and the files of the window stay as they were read
    std::vector<ImportFile> files = m_files;
    QStringList notDownloaded;
    Progress importing = progress();
    if (m_webImages > 0 && m_webImagesBox->isChecked()) {
        const Progress whole = progress();
        notDownloaded = downloadWebImages(
            files, [whole](int percent) { whole(percent * DOWNLOAD_SHARE / WHOLE); });
        importing = [whole](int percent) {
            whole(DOWNLOAD_SHARE + (percent * (WHOLE - DOWNLOAD_SHARE) / WHOLE));
        };
    }
    if (!m_actions.import(now, files, m_rows, m_kinds, importing, &outcome, &problem, &details)) {
        //: In Polish: Nie udało się zaimportować tekstów.
        failWork(tr("The texts could not be imported."), problem, details);
        updateFields();
        return;
    }
    m_outcome = outcome;
    const bool newBook = now.target == Target::NewBook;
    finishWork(outcomeText(now, outcome) + addedSentences(outcome),
               newBook ? QFileInfo(outcome.bookFile).absolutePath() : QString());
    progressBar()->hide();
    const bool inWindow = !newBook || outcome.bookOpened;
    m_showInNavigatorLink->setVisible(inWindow && m_actions.showInNavigator);
    m_openTextLink->setVisible(inWindow && !outcome.firstText.isEmpty() && m_actions.openFirstText);
    m_undoLink->setVisible(!newBook && m_actions.undo && !outcome.added.isEmpty());

    // What the files had that the import left out
    QStringList notes = omissionLines(m_files) + projectOmissions(m_files, outcome);
    if (!notes.isEmpty()) {
        //: Before what the import left out. In Polish: Import pominął:
        notes.prepend(tr("The import left out:"));
    }
    if (!notDownloaded.isEmpty()) {
        //: Before the images of Internet addresses that did not come. In Polish: Nie udało się
        //: pobrać tych obrazów; w ich miejscu jest opis:
        notes << tr("These images could not be downloaded; their descriptions are in their "
                    "places:")
              << notDownloaded;
    }
    setResultNotes(notes);
}

QString ImportBookDialog::outcomeText(const Choice& now, const Outcome& outcome) const {
    const QString words = QLocale().toString(checkedWords(m_rows));
    switch (now.target) {
        case Target::Book:
            if (outcome.parts > 0) {
                //: %n: the texts, %1: the parts, %2: the title of the book, %3: the words.
                //: In Polish: Do książki „%2” dodano %n tekst / teksty / tekstów
                //: w częściach: %1 (słowa: %3).
                return tr("Added %n texts in %1 parts to the book \"%2\" (%3 words).", nullptr,
                          outcome.texts)
                    .arg(outcome.parts)
                    .arg(m_book.title, words);
            }
            //: %n: the texts, %1: the title of the book, %2: the words. In Polish: Do
            //: książki „%1” dodano %n tekst / teksty / tekstów (słowa: %2).
            return tr("Added %n texts to the book \"%1\" (%2 words).", nullptr, outcome.texts)
                .arg(m_book.title, words);
        case Target::OtherFiles:
            //: %n: the files. In Polish: Do grupy „Inne pliki” dodano %n plik / pliki / plików.
            return tr("Added %n files to the group \"Other Files\".", nullptr, outcome.texts);
        case Target::NewBook:
            break;
    }
    //: %1: the title of the book, %n: its texts, %2: its folder. In Polish: Utworzono
    //: książkę „%1” z tekstami (%n) w folderze %2. Otworzy się po zamknięciu tego okna.
    return tr("Made the book \"%1\" of %n texts in the folder %2. It opens when this "
              "window closes.",
              nullptr, outcome.texts)
        .arg(now.newBook.title,
             QDir::toNativeSeparators(QFileInfo(outcome.bookFile).absolutePath()));
}

void ImportBookDialog::undoImport() {
    if (!m_actions.undo || m_outcome.added.isEmpty()) {
        return;
    }
    const bool undone = m_actions.undo(m_outcome);
    m_outcome = Outcome();
    finishWork(undone
                   //: After Undo Import. In Polish: Cofnięto import: książka jest taka jak przed
                   //: nim.
                   ? tr("The import is undone: the book is as it was before it.")
                   //: After Undo Import that could not delete everything. In Polish: Cofnięto
                   //: import, ale nie wszystkie pliki udało się usunąć.
                   : tr("The import is undone, but not every file could be deleted."),
               QString());
    m_showInNavigatorLink->hide();
    m_openTextLink->hide();
    m_undoLink->hide();
    setResultNotes({});
}

}  // namespace kalahari::gui::dialogs
