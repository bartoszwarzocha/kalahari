// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_extras.cpp
/// @brief The tab Annotations and Images of ImportBookDialog (of a project of Scrivener: Notes
/// and Materials): the comments and the tracked changes, the notes, snapshots and research of a
/// project, and the images and the notes of the files

#include "kalahari/editor/book_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/detail/import_book_dialog_internal.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"
#include "kalahari/gui/material_downloader.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QRadioButton>
#include <QTabWidget>
#include <QVBoxLayout>

#include <vector>

namespace kalahari::gui::dialogs {

using import_book::endTab;
using import_book::newTab;

namespace {

/// What the files that were read have beside their text
struct Extras {
    int comments = 0;          ///< The comments
    int changes = 0;           ///< The tracked changes
    int images = 0;            ///< The images in the files or next to them
    int missing = 0;           ///< The images whose files are missing
    QStringList missingNames;  ///< The addresses of the missing images
    int web = 0;               ///< The images of Internet addresses
    int footnotes = 0;         ///< The footnotes
    int endnotes = 0;          ///< The endnotes
    int snapshots = 0;         ///< The snapshots of the texts of a project of Scrivener
    int research = 0;          ///< The documents of the research of a project of Scrivener
};

/// Count the images of @p document in @p extras
void countImages(const editor::ImportDocument& document, Extras& extras) {
    for (const editor::ImportImage& image : document.images) {
        if (image.web) {
            ++extras.web;
        } else if (image.missing || image.data.isEmpty()) {
            ++extras.missing;
            extras.missingNames << image.address;
        } else {
            ++extras.images;
        }
    }
}

Extras extrasOf(const std::vector<ImportFile>& files) {
    Extras extras;
    for (const ImportFile& file : files) {
        if (!file.isRead()) {
            continue;
        }
        extras.comments += static_cast<int>(file.read->annotations.size());
        extras.changes += file.read->trackedChanges;
        countImages(*file.document, extras);
        for (const editor::ImportNote& note : file.document->notes) {
            ++(note.endnote ? extras.endnotes : extras.footnotes);
        }
        if (file.project) {
            extras.snapshots += file.project->snapshots();
            extras.research += static_cast<int>(file.project->research.size());
        }
    }
    return extras;
}

/// What the import does with the images and the notes of @p extras of files of @p format
QStringList imageSentences(const Extras& extras, ImportFormat format) {
    QStringList sentences;
    const bool none = extras.missing + extras.web == 0;
    if (extras.images > 0 && format == ImportFormat::Scrivener) {
        //: The images of the texts of a project of Scrivener. In Polish: Obrazy z tekstów (%n)
        //: trafią do obrazów książki.
        sentences << ImportBookDialog::tr(
            "The images of the texts (%n) go to the images of the book.", nullptr, extras.images);
    } else if (extras.images > 0 && format == ImportFormat::Docx) {
        //: The images of a Word document. In Polish: Obrazy z pliku (%n) trafią do obrazów
        //: książki, w rozmiarze z Worda, z przycięciem i tekstem alternatywnym.
        sentences << ImportBookDialog::tr(
            "The images of the file (%n) go to the images of the book, in their size "
            "of Word, with their crop and their alternative text.",
            nullptr, extras.images);
    } else if (extras.images > 0) {
        //: The images next to a Markdown file. In Polish: Obrazy z plików obok pliku Markdown
        //: (%n) trafią do obrazów książki.
        sentences << ImportBookDialog::tr(
            "The images of the files next to the Markdown file (%n) go to the images of the book.",
            nullptr, extras.images);
    } else if (none && format == ImportFormat::Scrivener) {
        //: In Polish: Teksty projektu nie mają obrazów.
        sentences << ImportBookDialog::tr("The texts of the project have no images.");
    } else if (none) {
        //: In Polish: Plik nie ma obrazów.
        sentences << ImportBookDialog::tr("The file has no images.");
    }
    if (extras.missing > 0) {
        //: %1: the names of the missing files. In Polish: Brakuje plików obrazów (%n): %1. W ich
        //: miejscu zostanie ich opis.
        sentences << ImportBookDialog::tr(
                         "The files of %n images are missing: %1. Their descriptions stay in "
                         "their places.",
                         nullptr, extras.missing)
                         .arg(extras.missingNames.join(QStringLiteral(", ")));
    }
    if (extras.footnotes + extras.endnotes > 0) {
        //: In Polish: Przypisy dolne (%1) i końcowe (%2) zostają przypisami, a numery nadaje
        //: im Kalahari.
        sentences << ImportBookDialog::tr(
                         "The footnotes (%1) and the endnotes (%2) stay notes, and Kalahari "
                         "numbers them.")
                         .arg(extras.footnotes)
                         .arg(extras.endnotes);
    }
    return sentences;
}

}  // namespace

void ImportBookDialog::buildExtrasTab() {
    // The annotations and the images
    //: A tab of the window of the import: the annotations and the images. In Polish: Uwagi
    //: i o&brazy
    QGridLayout* extras = newTab(m_tabs, tr("Annotations and Ima&ges"));
    m_extrasTab = extras->parentWidget();
    extras->addWidget(newNotesGroup(), 0, 0, 1, 2);
    extras->addWidget(newProjectGroup(), 0, 0, 1, 2);
    //: A group of the window of the import of a project of Scrivener. In Polish: Do Warsztatu
    m_researchGroup = new QGroupBox(tr("To the Workshop"), m_extrasTab);
    auto* research = new QVBoxLayout(m_researchGroup);
    m_researchBox = new QCheckBox(m_researchGroup);
    research->addWidget(withRemark(
        m_researchBox,
        newRemark(m_researchGroup,
                  //: Under the research of a project of Scrivener. In Polish: Teksty jako
                  //: notatki robocze, a obrazy, pliki PDF, strony internetowe i inne pliki jako
                  //: materiały tych rodzajów.
                  tr("The texts as working notes, and the pictures, the PDF files, the web pages "
                     "and the other files as materials of their kinds."))));
    m_researchGroup->hide();
    // Beside the images (showExtrasFormat()), so that the tab is no higher than the others
    extras->addWidget(m_researchGroup, 1, 0);
    extras->setColumnStretch(0, 1);

    //: A group of the window of the import. In Polish: Obrazy i przypisy
    m_imagesGroup = new QGroupBox(tr("Images and Notes"), m_extrasTab);
    auto* images = new QVBoxLayout(m_imagesGroup);
    m_imagesLabel = new QLabel(m_imagesGroup);
    m_imagesLabel->setTextFormat(Qt::PlainText);
    m_imagesLabel->setWordWrap(true);
    images->addWidget(m_imagesLabel);
    // The program connects to the Internet only on the writer's wish
    m_webImagesBox = new QCheckBox(m_imagesGroup);
    m_webImagesOption = withRemark(
        m_webImagesBox,
        newRemark(m_imagesGroup,
                  //: Under the download of the images of Internet addresses; %1: the most of an
                  //: image, e.g. 50 MB. In Polish: Gdy import się zacznie, program połączy się
                  //: z adresami podanymi w plikach i pobierze obrazy (każdy do %1). Bez tej
                  //: opcji, a także gdy obrazu nie uda się pobrać, w jego miejscu zostanie opis.
                  tr("When the import starts, the program connects to the addresses in the files "
                     "and downloads the images (each up to %1). Without it, or when an image "
                     "cannot be downloaded, its description stays in its place.")
                      .arg(QLocale().formattedDataSize(MaterialDownloader::MAXIMUM_PICTURE, 0))));
    images->addWidget(m_webImagesOption);
    m_webImagesOption->hide();
    extras->addWidget(m_imagesGroup, 2, 0, 1, 2);
    endTab(extras);
}

QGroupBox* ImportBookDialog::newNotesGroup() {
    //: A group of the window of the import. In Polish: Uwagi
    m_notesGroup = new QGroupBox(tr("Annotations"), m_extrasTab);
    auto* notes = new QGridLayout(m_notesGroup);
    m_commentsBox = new QCheckBox(m_notesGroup);
    m_commentsOption = withRemark(
        m_commentsBox,
        newRemark(m_notesGroup,
                  //: Under the comments as annotations. In Polish: Z autorem, datą
                  //: i rozwiązaniem. Komentarz zaczynający się od „Do zrobienia:” albo
                  //: „Notatka:” (tak zapisuje je eksport Kalahari) staje się zadaniem
                  //: albo notatką. Odpowiedzi trafiają do treści uwagi.
                  tr("With the author, the date and whether it is resolved. A comment that "
                     "starts with \"To do:\" or \"Note:\" (as the export of Kalahari writes "
                     "them) becomes a to-do or a note. The replies go to the text of the "
                     "annotation.")));
    notes->addWidget(m_commentsOption, 0, 0, 1, 2);
    m_noCommentsNote = newRemark(
        m_notesGroup,
        //: In the group of the annotations, for Markdown. In Polish:
        //: Markdown nie ma komentarzy; komentarze HTML (<!-- -->)
        //: program pomija.
        tr("Markdown has no comments; the program leaves out the comments of "
           "HTML (<!-- -->)."));
    notes->addWidget(m_noCommentsNote, 1, 0, 1, 2);
    m_changes = new QWidget(m_notesGroup);
    auto* changes = new QHBoxLayout(m_changes);
    changes->setContentsMargins(0, 0, 0, 0);
    m_changesLabel = new QLabel(m_changes);
    //: In Polish: Przyjmij &wszystkie
    m_acceptChangesButton = new QRadioButton(tr("Accept &all"), m_changes);
    //: In Polish: &Odrzuć wszystkie
    m_rejectButton = new QRadioButton(tr("&Reject all"), m_changes);
    changes->addWidget(m_changesLabel);
    changes->addWidget(m_acceptChangesButton);
    changes->addWidget(m_rejectButton);
    changes->addStretch(1);
    notes->addWidget(m_changes, 2, 0, 1, 2);
    return m_notesGroup;
}

QGroupBox* ImportBookDialog::newProjectGroup() {
    // A project of Scrivener: what its documents say of themselves
    //: A group of the window of the import of a project of Scrivener. In Polish: Do elementów
    //: książki
    m_projectGroup = new QGroupBox(tr("To the Elements of the Book"), m_extrasTab);
    auto* project = new QGridLayout(m_projectGroup);
    //: In Polish: Streszczenia na p&oczątku notatek
    m_synopsesBox = new QCheckBox(tr("S&ynopses at the start of the notes"), m_projectGroup);
    //: In Polish: Notatki dokumentów jako &notatki
    m_projectNotesBox = new QCheckBox(tr("&Notes of the documents as notes"), m_projectGroup);
    //: In Polish: Komentarze i adnotacje jako &uwagi
    m_projectCommentsBox =
        new QCheckBox(tr("Comments and inline annotations as &annotations"), m_projectGroup);
    m_snapshotsBox = new QCheckBox(m_projectGroup);
    project->addWidget(m_synopsesBox, 0, 0);
    project->addWidget(m_projectNotesBox, 0, 1);
    project->addWidget(m_projectCommentsBox, 1, 0);
    project->addWidget(m_snapshotsBox, 1, 1);
    project->addWidget(
        newRemark(m_projectGroup,
                  //: Under the notes of a project of Scrivener. In Polish: Stany: „To Do”
                  //: i „First Draft” – Szkic, „Revised Draft” – Poprawki, „Final Draft” i „Done”
                  //: – Gotowy. Etykiety, słowa kluczowe i sceny – do notatek tekstów.
                  tr("Statuses: \"To Do\" and \"First Draft\" – Draft, \"Revised Draft\" – "
                     "Revision, \"Final Draft\" and \"Done\" – Final. The labels, the keywords "
                     "and the scenes go to the notes of the texts.")),
        2, 0, 1, 2);
    m_projectGroup->hide();
    return m_projectGroup;
}

void ImportBookDialog::connectExtrasFields() {
    connect(m_rejectButton, &QRadioButton::toggled, this, [this]() {
        if (m_filling) {
            return;
        }
        dropFailure();
        for (ImportFile& each : m_files) {
            resolveChanges(each, m_rejectButton->isChecked());
        }
        splitFiles();
        showStyles();
        showExtras();
    });
    for (QCheckBox* box : {m_commentsBox, m_synopsesBox, m_projectNotesBox, m_projectCommentsBox,
                           m_snapshotsBox, m_researchBox}) {
        connect(box, &QCheckBox::toggled, this, &ImportBookDialog::dropFailure);
    }
}

void ImportBookDialog::showExtrasFormat(ImportFormat now) {
    const bool project = now == ImportFormat::Scrivener;
    const bool word = now == ImportFormat::Docx;
    m_tabs->setTabVisible(m_tabs->indexOf(m_extrasTab),
                          now != ImportFormat::PlainText && now != ImportFormat::Plugin);
    m_tabs->setTabText(m_tabs->indexOf(m_extrasTab),
                       project
                           //: A tab of the window of the import of a project of Scrivener: its
                           //: notes and its research. In Polish: Notatki i mate&riały
                           ? tr("Notes and Mat&erials")
                           //: A tab of the window of the import: the annotations and the images.
                           //: In Polish: Uwagi i o&brazy
                           : tr("Annotations and Ima&ges"));
    m_notesGroup->setVisible(!project);
    m_projectGroup->setVisible(project);
    m_researchGroup->setVisible(project);
    // A project: its research beside the images; the other formats: the images across the tab
    auto* extras = qobject_cast<QGridLayout*>(m_extrasTab->layout());
    extras->removeWidget(m_imagesGroup);
    if (project) {
        extras->addWidget(m_imagesGroup, 1, 1);
    } else {
        extras->addWidget(m_imagesGroup, 2, 0, 1, 2);
    }
    m_commentsOption->setVisible(word);
    m_noCommentsNote->setVisible(!word);
}

void ImportBookDialog::showExtras() {
    const Extras extras = extrasOf(m_files);
    //: %n: the comments of the files. In Polish: &Komentarze Worda jako uwagi (%n)
    m_commentsBox->setText(tr("&Word comments as annotations (%n)", nullptr, extras.comments));
    m_commentsBox->setEnabled(extras.comments > 0);
    //: %n: the tracked changes of the files. In Polish: Zmiany śledzone (%n):
    m_changesLabel->setText(tr("Tracked changes (%n):", nullptr, extras.changes));
    m_changes->setVisible(format() == ImportFormat::Docx && extras.changes > 0);

    // A project of Scrivener: its snapshots and its research
    //: %n: the snapshots of the texts of the project. In Polish: Migawki jako &wersje tekstów (%n)
    m_snapshotsBox->setText(
        tr("Snapshots as &versions of the texts (%n)", nullptr, extras.snapshots));
    m_snapshotsBox->setEnabled(extras.snapshots > 0);
    //: %n: the documents of the research of the project. In Polish: &Folder „Research” (%n)
    m_researchBox->setText(tr("The folder \"&Research\" (%n)", nullptr, extras.research));
    m_researchBox->setEnabled(extras.research > 0);

    m_imagesLabel->setText(imageSentences(extras, format()).join(QLatin1Char(' ')));
    m_webImages = extras.web;
    //: %n: the images of Internet addresses of the files. In Polish: Pobierz obrazy z adresów
    //: &internetowych (%n)
    m_webImagesBox->setText(
        tr("Download the &images of Internet addresses (%n)", nullptr, extras.web));
    m_webImagesOption->setVisible(extras.web > 0);
}

QString ImportBookDialog::imagesText() const {
    return m_imagesLabel->text();
}

}  // namespace kalahari::gui::dialogs
