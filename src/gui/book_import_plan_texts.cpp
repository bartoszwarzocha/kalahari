// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_plan_texts.cpp
/// @brief The texts and the parts of an import: the rows of the files with their kinds and
///        titles, and the texts the checked rows become

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/scrivener_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/book_import_texts.h"

#include <QFileInfo>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <map>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// The pieces of @p file: the texts of a project, or the division of its document as @p split
/// says (one piece when @p wholeFiles)
std::vector<editor::ImportPiece> piecesOf(const ImportFile& file, const editor::SplitOptions& split,
                                          bool wholeFiles) {
    if (file.project) {
        return file.project->pieces;
    }
    editor::SplitOptions options = split;
    if (wholeFiles) {
        options.mode = editor::SplitMode::Whole;
    }
    return editor::splitDocument(*file.document, options);
}

/// The kind of @p row: of a part, the kind of a part; of a short text before the first title
/// of the first file (@p firstFile), a title page, which also names a text without a title;
/// else the kind its title names, or the main text kind
void chooseKind(ImportRow& row, bool firstFile, const ImportKinds& kinds) {
    const editor::ImportPiece& piece = row.piece;
    if (piece.part) {
        row.kind = kinds.part.reference();
        return;
    }
    if (piece.beforeTitles && kinds.titlePage && piece.words <= TITLE_PAGE_WORDS && firstFile) {
        row.kind = kinds.titlePage.reference();
        if (const ImportKind* kind = kinds.find(row.kind);
            kind != nullptr && piece.title.isEmpty()) {
            row.title = kind->name;
        }
        return;
    }
    const QString named = editor::kindOfTitle(row.title, kinds.titles);
    row.kind = !named.isEmpty() && kinds.find(named) != nullptr ? named : kinds.main.reference();
}

/// A kind the book can have no more of: its texts in @p rows are unchecked
void uncheckFull(std::vector<ImportRow>& rows, const ImportKinds& kinds) {
    std::map<QString, int> taken;
    for (ImportRow& row : rows) {
        const ImportKind* kind = row.piece.part ? nullptr : kinds.find(row.kind);
        if (kind == nullptr || kind->room < 0) {
            continue;
        }
        if (taken[row.kind] >= kind->room) {
            row.checked = false;
            row.full = true;
        } else {
            ++taken[row.kind];
        }
    }
}

/// The row after the texts of the part row @p row of @p rows
size_t partEnd(const std::vector<ImportRow>& rows, size_t row) {
    size_t end = row + 1;
    while (end < rows.size() && rows[end].piece.inPart && rows[end].file == rows[row].file) {
        ++end;
    }
    return end;
}

/// What a project says of a text or a part, as @p take has it: its notes, status and versions
void addDetails(ImportedText& text, const ImportFile& file, const ImportRow& row,
                const editor::ImportKmlOptions& options, const ImportDetails& take) {
    if (!file.project || !file.document || row.text < 0 ||
        static_cast<size_t>(row.text) >= file.project->details.size()) {
        return;
    }
    const ImportTextDetails& details = file.project->details[static_cast<size_t>(row.text)];
    text.notes = importNotes(details, take);
    if (row.piece.part) {
        return;
    }
    if (take.statuses) {
        text.status = editor::scrivenerBookStatus(details.status);
    }
    if (!take.snapshots) {
        return;
    }
    for (const ImportSnapshot& snapshot : details.snapshots) {
        editor::ImportPiece piece;
        piece.from = snapshot.from;
        piece.to = snapshot.to;
        text.versions.push_back({.kml = editor::importKml(*file.document, piece, options),
                                 .name = snapshot.title,
                                 .created = snapshot.created});
    }
}

/// How the KML of the texts of file @p file is written (@p options by the index of the file)
const editor::ImportKmlOptions& optionsOf(const std::vector<editor::ImportKmlOptions>& options,
                                          size_t file) {
    static const editor::ImportKmlOptions none;
    return file < options.size() ? options[file] : none;
}

/// The text of @p row (not a part) of @p files: its KML as @p options says, with what a project
/// says of it
ImportedText textOf(const ImportRow& row, const std::vector<ImportFile>& files,
                    const ImportKinds& kinds, const std::vector<editor::ImportKmlOptions>& options,
                    const ImportDetails& details) {
    ImportedText text;
    text.title = row.title.trimmed();
    const ImportKind* kind = kinds.find(row.kind);
    text.kind = kind != nullptr ? kind->kind : kinds.main;
    if (const auto file = static_cast<size_t>(row.file);
        file < files.size() && files[file].isRead()) {
        text.kml = editor::importKml(*files[file].document, row.piece, optionsOf(options, file));
        addDetails(text, files[file], row, optionsOf(options, file), details);
    }
    return text;
}

/// The part of the part row @p row of @p rows with its checked texts (textOf()); of a book
/// without parts, the texts one after another; none: no text of it is checked
std::vector<ImportedText> partOf(const std::vector<ImportRow>& rows, size_t row,
                                 const std::vector<ImportFile>& files, const ImportKinds& kinds,
                                 const std::vector<editor::ImportKmlOptions>& options,
                                 const ImportDetails& details) {
    const ImportRow& top = rows[row];
    std::vector<ImportedText> inside;
    const size_t end = partEnd(rows, row);
    for (size_t i = row + 1; i < end; ++i) {
        if (rows[i].checked) {
            inside.push_back(textOf(rows[i], files, kinds, options, details));
        }
    }
    if (inside.empty() || !kinds.part) {
        return inside;
    }
    ImportedText part;
    part.title = top.title.trimmed();
    part.kind = kinds.part;
    part.texts = std::move(inside);
    if (const auto file = static_cast<size_t>(top.file); file < files.size()) {
        addDetails(part, files[file], top, optionsOf(options, file), details);
    }
    std::vector<ImportedText> parts;
    parts.push_back(std::move(part));  // a list in braces would copy the part with its texts
    return parts;
}

}  // namespace

std::vector<ImportRow> importRows(const std::vector<ImportFile>& files,
                                  const editor::SplitOptions& split, bool wholeFiles,
                                  const ImportKinds& kinds) {
    std::vector<ImportRow> rows;
    for (size_t i = 0; i < files.size(); ++i) {
        const ImportFile& file = files[i];
        if (!file.isRead()) {
            continue;
        }
        const QString fileTitle = QFileInfo(file.path).completeBaseName();
        const std::vector<editor::ImportPiece> pieces = piecesOf(file, split, wholeFiles);
        for (size_t p = 0; p < pieces.size(); ++p) {
            ImportRow row;
            row.file = static_cast<int>(i);
            row.piece = pieces[p];
            row.text = file.project ? static_cast<int>(p) : -1;
            row.title = row.piece.title.isEmpty() ? fileTitle : row.piece.title;
            chooseKind(row, i == 0, kinds);
            rows.push_back(std::move(row));
        }
    }
    uncheckFull(rows, kinds);
    return rows;
}

QStringList fullKinds(const std::vector<ImportRow>& rows, const ImportKinds& kinds) {
    QStringList full;
    std::map<QString, int> taken;
    for (const ImportRow& row : rows) {
        const ImportKind* kind = row.piece.part || !row.checked ? nullptr : kinds.find(row.kind);
        if (kind == nullptr || kind->room < 0) {
            continue;
        }
        if (++taken[row.kind] > kind->room && !full.contains(row.kind)) {
            full << row.kind;
        }
    }
    return full;
}

bool isChecked(const std::vector<ImportRow>& rows, size_t row) {
    if (row >= rows.size()) {
        return false;
    }
    if (!rows[row].piece.part) {
        return rows[row].checked;
    }
    const auto first = rows.begin() + static_cast<std::ptrdiff_t>(row) + 1;
    const auto end = rows.begin() + static_cast<std::ptrdiff_t>(partEnd(rows, row));
    return std::ranges::any_of(first, end, [](const ImportRow& text) { return text.checked; });
}

std::vector<ImportedText> importedTexts(const std::vector<ImportFile>& files,
                                        const std::vector<ImportRow>& rows,
                                        const ImportKinds& kinds,
                                        const std::vector<editor::ImportKmlOptions>& options,
                                        const ImportDetails& details) {
    std::vector<ImportedText> texts;
    for (size_t i = 0; i < rows.size(); ++i) {
        const ImportRow& row = rows[i];
        if (row.piece.inPart) {
            continue;  // with its part
        }
        if (row.piece.part) {
            std::ranges::move(partOf(rows, i, files, kinds, options, details),
                              std::back_inserter(texts));
        } else if (row.checked) {
            texts.push_back(textOf(row, files, kinds, options, details));
        }
    }
    return texts;
}

int checkedWords(const std::vector<ImportRow>& rows) {
    int words = 0;
    for (const ImportRow& row : rows) {
        if (!row.piece.part && row.checked) {
            words += row.piece.words;
        }
    }
    return words;
}

}  // namespace kalahari::gui
