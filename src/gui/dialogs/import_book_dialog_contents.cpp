// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog_contents.cpp
/// @brief What the tab File of ImportBookDialog says is in the files: their paragraphs, headings,
/// images, notes, comments and properties, and what is in a project of Scrivener

#include "kalahari/editor/book_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"

#include <QString>
#include <QStringList>

#include <algorithm>
#include <cstddef>
#include <map>
#include <vector>

namespace kalahari::gui::dialogs {

namespace {

/// What is in the files that were read
struct Contents {
    int paragraphs = 0;           ///< The paragraphs of the text, without the headings
    std::map<int, int> headings;  ///< How many headings of each level
    int images = 0;               ///< The images
    int notes = 0;                ///< The footnotes and the endnotes
    int comments = 0;             ///< The comments
    int changes = 0;              ///< The tracked changes
    QString title;                ///< Of the first file that has a title
    QString author;               ///< Of the same file
};

/// The paragraphs of the text of @p document, without the headings
int paragraphsOf(const editor::ImportDocument& document) {
    return static_cast<int>(
        std::ranges::count_if(document.blocks, [&document](const editor::ImportBlock& block) {
            return block.kind == editor::ImportBlock::Kind::Paragraph &&
                   document.headingLevelOf(block) == 0;
        }));
}

Contents contentsOf(const std::vector<ImportFile>& files) {
    Contents contents;
    for (const ImportFile& file : files) {
        if (!file.isRead()) {
            continue;
        }
        const editor::ImportDocument& document = *file.document;
        contents.paragraphs += paragraphsOf(document);
        for (const auto& [level, count] : editor::headingCounts(document)) {
            contents.headings[level] += count;
        }
        contents.images += static_cast<int>(document.images.size());
        contents.notes += static_cast<int>(document.notes.size());
        contents.comments += static_cast<int>(document.annotations.size());
        contents.changes += file.read->trackedChanges;
        if (contents.title.isEmpty()) {
            contents.title = document.title;
            contents.author = document.author;
        }
    }
    return contents;
}

/// @p contents in a sentence, and the properties of the first file in another
QString contentsSentences(const Contents& contents) {
    QStringList parts;
    //: What is in the files. In Polish: %n akapit / akapity / akapitów
    parts << ImportBookDialog::tr("%n paragraphs", nullptr, contents.paragraphs);
    for (const auto& [level, count] : contents.headings) {
        //: What is in the files; %1: the level. In Polish: %n nagłówek %1 / nagłówki %1 /
        //: nagłówków %1
        parts << ImportBookDialog::tr("%n headings %1", nullptr, count).arg(level);
    }
    if (contents.images > 0) {
        //: In Polish: %n obraz / obrazy / obrazów
        parts << ImportBookDialog::tr("%n images", nullptr, contents.images);
    }
    if (contents.notes > 0) {
        //: In Polish: %n przypis / przypisy / przypisów
        parts << ImportBookDialog::tr("%n notes", nullptr, contents.notes);
    }
    if (contents.comments > 0) {
        //: In Polish: %n komentarz / komentarze / komentarzy
        parts << ImportBookDialog::tr("%n comments", nullptr, contents.comments);
    }
    if (contents.changes > 0) {
        //: In Polish: %n zmiana śledzona / zmiany śledzone / zmian śledzonych
        parts << ImportBookDialog::tr("%n tracked changes", nullptr, contents.changes);
    }
    QString sentences = parts.join(QStringLiteral(", ")) + QLatin1Char('.');
    if (!contents.title.isEmpty() && !contents.author.isEmpty()) {
        //: After what is in the file; %1: its title, %2: its author. In Polish: Z właściwości
        //: pliku: tytuł „%1”, autor %2.
        sentences += QLatin1Char(' ') +
                     ImportBookDialog::tr("From its properties: the title \"%1\", the author %2.")
                         .arg(contents.title, contents.author);
    } else if (!contents.title.isEmpty()) {
        //: After what is in the file; %1: its title. In Polish: Z właściwości pliku: tytuł „%1”.
        sentences += QLatin1Char(' ') +
                     ImportBookDialog::tr("From its properties: the title \"%1\".")
                         .arg(contents.title);
    }
    return sentences;
}

/// What is in the draft of @p project: its parts, texts, scenes and words
QString draftSentence(const ImportProject& project) {
    int parts = 0;
    int texts = 0;
    int scenes = 0;
    int words = 0;
    for (size_t i = 0; i < project.pieces.size(); ++i) {
        const editor::ImportPiece& piece = project.pieces[i];
        if (piece.part) {
            ++parts;
            continue;
        }
        ++texts;
        words += piece.words;
        if (i < project.details.size()) {
            scenes += static_cast<int>(project.details[i].scenes.size());
        }
    }
    QStringList draft;
    if (parts > 0) {
        //: What is in the draft of a project of Scrivener. In Polish: %n część / części /
        //: części
        draft << ImportBookDialog::tr("%n parts", nullptr, parts);
    }
    //: In Polish: %n tekst / teksty / tekstów
    draft << ImportBookDialog::tr("%n texts", nullptr, texts);
    if (scenes > 0) {
        //: The documents in the texts after their first. In Polish: %n scena / sceny / scen
        draft << ImportBookDialog::tr("%n scenes", nullptr, scenes);
    }
    //: In Polish: %n słowo / słowa / słów
    draft << ImportBookDialog::tr("%n words", nullptr, words);
    if (project.draftName.isEmpty()) {
        //: What is in the draft of a project of Scrivener whose draft has no title; %1: what
        //: is in it. In Polish: W szkicu: %1.
        return ImportBookDialog::tr("In the draft: %1.").arg(draft.join(QStringLiteral(", ")));
    }
    //: What is in the draft of a project of Scrivener; %1: the title of the draft
    //: ("Manuscript"), %2: what is in it. In Polish: W „%1”: %2.
    return ImportBookDialog::tr("In \"%1\": %2.")
        .arg(project.draftName, draft.join(QStringLiteral(", ")));
}

/// What else is in @p project: its research, its snapshots and its Trash; empty: nothing
QString alsoSentence(const ImportProject& project) {
    QStringList more;
    if (!project.research.empty()) {
        //: In Polish: w „Research”: %n element / elementy / elementów
        more << ImportBookDialog::tr("in \"Research\": %n items", nullptr,
                                     static_cast<int>(project.research.size()));
    }
    if (const int snapshots = project.snapshots() + project.sceneSnapshots; snapshots > 0) {
        //: In Polish: %n migawka / migawki / migawek
        more << ImportBookDialog::tr("%n snapshots", nullptr, snapshots);
    }
    if (project.trash > 0) {
        //: In Polish: w Koszu: %n dokument / dokumenty / dokumentów
        more << ImportBookDialog::tr("in the Trash: %n documents", nullptr, project.trash);
    }
    //: After what is in the draft; %1: the research, the snapshots and the Trash. In
    //: Polish: Także %1.
    return more.isEmpty() ? QString()
                          : ImportBookDialog::tr("Also %1.").arg(more.join(QStringLiteral(", ")));
}

/// What is in the project of Scrivener of @p files (the first one that was read)
QString projectContents(const std::vector<ImportFile>& files) {
    const auto file = std::ranges::find_if(files, [](const ImportFile& each) {
        return each.isRead() && each.project;
    });
    if (file == files.cend()) {
        return {};
    }
    const ImportProject& project = *file->project;
    QStringList sentences{draftSentence(project)};
    if (const QString also = alsoSentence(project); !also.isEmpty()) {
        sentences << also;
    }
    if (!project.title.isEmpty()) {
        //: After what is in the project; %1: its title. In Polish: Tytuł z projektu: „%1”.
        sentences << ImportBookDialog::tr("The title of the project: \"%1\".").arg(project.title);
    }
    return sentences.join(QLatin1Char(' '));
}

}  // namespace

QString ImportBookDialog::filesContents() const {
    const bool project = format() == ImportFormat::Scrivener;
    if (m_files.empty()) {
        return project
                   //: When no project of Scrivener is chosen yet. In Polish: Brak projektu –
                   //: wybierz go przyciskiem Wybierz…
                   ? tr("No project: choose it with Choose...")
                   //: Under the empty list of the files. In Polish: Brak plików – wybierz je
                   //: przyciskiem Dodaj…
                   : tr("No files: choose them with Add...");
    }
    return project ? projectContents(m_files) : contentsSentences(contentsOf(m_files));
}

}  // namespace kalahari::gui::dialogs
