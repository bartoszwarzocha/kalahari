// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_plan_project.cpp
/// @brief A project of Scrivener in an import: its document (the draft, the snapshots and the
///        research), the notes of its texts and the materials of its research

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/scrivener_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/book_import_texts.h"
#include "kalahari/gui/detail/book_import_plan_internal.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>
#include <QStringList>

#include <cstddef>
#include <memory>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// @brief The context of the translations of what an import adds to a book
struct BookImportPlan {
    Q_DECLARE_TR_FUNCTIONS(BookImportPlan)
};

// =============================================================================

/// Append a document of a project after its draft (a snapshot, a text of the research): its
/// paragraphs, what it left out and its tracked changes are not counted with the draft's
void appendAfterDraft(editor::ImportDocument& document, editor::ImportDocument added, size_t* from,
                      size_t* to) {
    for (editor::ImportStyle& style : added.styles) {
        style.paragraphs = 0;
    }
    added.omissions.clear();
    added.trackedChanges = 0;
    *from = document.blocks.size();
    editor::appendImportDocument(document, std::move(added));
    *to = document.blocks.size();
}

/// The kind of a material of a file of the research of its type in the binder
ImportMaterial::Kind materialKindOf(const QString& type) {
    if (type.compare(QLatin1String("Image"), Qt::CaseInsensitive) == 0) {
        return ImportMaterial::Kind::Picture;
    }
    if (type.compare(QLatin1String("PDF"), Qt::CaseInsensitive) == 0) {
        return ImportMaterial::Kind::Document;
    }
    if (type.compare(QLatin1String("WebArchive"), Qt::CaseInsensitive) == 0) {
        return ImportMaterial::Kind::WebPage;
    }
    return ImportMaterial::Kind::File;
}

/// A document of the research: a file, or a text (also of a folder) with something in it
void addMaterial(const editor::ScrivenerItem& item, editor::ImportDocument& document,
                 std::vector<ImportMaterial>& research) {
    ImportMaterial material;
    material.title = item.title.trimmed();
    material.synopsis = item.synopsis.trimmed();
    material.notes = item.notes.trimmed();
    if (item.kind == editor::ScrivenerItem::Kind::File) {
        material.kind = materialKindOf(item.type);
        material.file = item.file;
        research.push_back(std::move(material));
    } else if (item.hasText() || !material.synopsis.isEmpty() || !material.notes.isEmpty()) {
        material.kind = ImportMaterial::Kind::Note;
        appendAfterDraft(document, item.text, &material.from, &material.to);
        research.push_back(std::move(material));
    }
}

/// The documents of the research, those in folders too, in the binder's order: the files, and
/// the texts (those of the folders) with something in them
void addResearch(const std::vector<editor::ScrivenerItem>& items, editor::ImportDocument& document,
                 std::vector<ImportMaterial>& research) {
    std::vector<const editor::ScrivenerItem*> waiting;  // the next item at the back
    const auto wait = [&waiting](const std::vector<editor::ScrivenerItem>& those) {
        for (const editor::ScrivenerItem& item : std::views::reverse(those)) {
            waiting.push_back(&item);
        }
    };
    wait(items);
    while (!waiting.empty()) {
        const editor::ScrivenerItem& item = *waiting.back();
        waiting.pop_back();
        addMaterial(item, document, research);
        wait(item.children);  // before the items after it
    }
}

/// The document of a project: its draft, then the snapshots of its texts and its research
editor::ImportDocument projectDocument(const editor::ScrivenerProject& project,
                                       const editor::ScrivenerDraftOptions& options,
                                       ImportProject* read) {
    editor::ScrivenerDraft draft = editor::scrivenerDraft(project, options);
    read->title = project.title.trimmed();
    read->draftName = project.draftName.trimmed();
    read->excluded = draft.excluded;
    read->sceneSnapshots = draft.sceneSnapshots;
    read->trash = project.trash;
    editor::ImportDocument document = std::move(draft.document);
    read->draftBlocks = document.blocks.size();
    for (editor::ScrivenerText& text : draft.texts) {
        read->pieces.push_back(text.piece);
        ImportTextDetails details;
        details.synopsis = text.synopsis.trimmed();
        details.notes = text.notes.trimmed();
        details.label = text.label;
        details.status = text.status;
        details.keywords = text.keywords;
        details.scenes = std::move(text.scenes);
        for (editor::ScrivenerSnapshot& snapshot : text.snapshots) {
            ImportSnapshot version;
            version.title = snapshot.title.trimmed();
            version.created = snapshot.created;
            appendAfterDraft(document, std::move(snapshot.text), &version.from, &version.to);
            details.snapshots.push_back(std::move(version));
        }
        read->details.push_back(std::move(details));
    }
    addResearch(project.research, document, read->research);
    return document;
}

/// The label, a status of the project the book has no status of, and the keywords, a line each
QStringList aboutOf(const QString& label, const QString& status, const QStringList& keywords) {
    QStringList lines;
    if (!label.trimmed().isEmpty()) {
        //: The label of a document of Scrivener, in the notes of an imported text. In Polish:
        //: Etykieta: %1
        lines << BookImportPlan::tr("Label: %1").arg(label.trimmed());
    }
    if (!status.trimmed().isEmpty() && editor::scrivenerBookStatus(status).isEmpty()) {
        //: A status of Scrivener the book has no status of, in the notes of an imported text.
        //: In Polish: Stan: %1
        lines << BookImportPlan::tr("Status: %1").arg(status.trimmed());
    }
    if (!keywords.isEmpty()) {
        //: The keywords of a document of Scrivener, in the notes of an imported text. In
        //: Polish: Słowa kluczowe: %1
        lines << BookImportPlan::tr("Keywords: %1").arg(keywords.join(QStringLiteral(", ")));
    }
    return lines;
}

/// What @p scene says of itself, as @p take has it, under its title; empty: nothing
QString sceneNotes(const editor::ScrivenerScene& scene, const ImportDetails& take) {
    QStringList lines;
    if (take.synopses && !scene.synopsis.trimmed().isEmpty()) {
        lines << scene.synopsis.trimmed();
    }
    if (take.notes) {
        if (!scene.notes.trimmed().isEmpty()) {
            lines << scene.notes.trimmed();
        }
        lines += aboutOf(scene.label, scene.status, scene.keywords);
    }
    if (lines.isEmpty()) {
        return {};
    }
    //: A scene of Scrivener without a title, in the notes of an imported text. In Polish:
    //: Scena bez tytułu
    const QString title = scene.title.trimmed().isEmpty() ? BookImportPlan::tr("Untitled scene")
                                                          : scene.title.trimmed();
    lines.prepend(title);
    return lines.join(QLatin1Char('\n'));
}

/// The id of the kind of the material of the Workshop a material of the research becomes
QString materialKindId(ImportMaterial::Kind kind) {
    switch (kind) {
        case ImportMaterial::Kind::Note:
            return QStringLiteral("work_note");
        case ImportMaterial::Kind::Picture:
            return QStringLiteral("picture");
        case ImportMaterial::Kind::Document:
            return QStringLiteral("document");
        case ImportMaterial::Kind::WebPage:
            return QStringLiteral("web_page");
        case ImportMaterial::Kind::File:
            break;
    }
    return QStringLiteral("other_file");
}

/// The material of the Workshop @p material of the research of a project becomes: a note of
/// the text of @p document in KML as @p written says, or a file
ImportedMaterial materialOf(const ImportMaterial& material, const editor::ImportDocument& document,
                            const editor::ImportKmlOptions& written) {
    ImportedMaterial made;
    made.title = material.title;
    if (made.title.isEmpty()) {
        made.title = QFileInfo(material.file).completeBaseName();
    }
    if (made.title.isEmpty()) {
        //: The title of a document of the research of Scrivener without one. In Polish:
        //: Bez tytułu
        made.title = BookImportPlan::tr("Untitled");
    }
    made.kind = materialKindId(material.kind);
    if (material.kind != ImportMaterial::Kind::Note) {
        made.file = material.file;
        made.description = materialNotes(material);
        return made;
    }
    editor::ImportPiece piece;
    piece.from = material.from;
    piece.to = material.to;
    made.kml = editor::importKml(document, piece, written);
    made.notes = materialNotes(material);
    return made;
}

}  // namespace

int ImportProject::snapshots() const {
    int count = 0;
    for (const ImportTextDetails& each : details) {
        count += static_cast<int>(each.snapshots.size());
    }
    return count;
}

QString importNotes(const ImportTextDetails& details, const ImportDetails& take) {
    QStringList paragraphs;
    if (take.synopses && !details.synopsis.trimmed().isEmpty()) {
        //: Before the synopsis of a document of Scrivener, at the start of the notes of an
        //: imported text. In Polish: Streszczenie:
        paragraphs << BookImportPlan::tr("Synopsis:") + QLatin1Char('\n') +
                          details.synopsis.trimmed();
    }
    if (take.notes && !details.notes.trimmed().isEmpty()) {
        paragraphs << details.notes.trimmed();
    }
    if (const QStringList about =
            take.notes ? aboutOf(details.label, details.status, details.keywords) : QStringList();
        !about.isEmpty()) {
        paragraphs << about.join(QLatin1Char('\n'));
    }
    QStringList scenes;
    for (const editor::ScrivenerScene& scene : details.scenes) {
        if (const QString notes = sceneNotes(scene, take); !notes.isEmpty()) {
            scenes << notes;
        }
    }
    if (!scenes.isEmpty()) {
        //: The heading of what the scenes of Scrivener say of themselves, in the notes of an
        //: imported text. In Polish: Sceny:
        paragraphs << BookImportPlan::tr("Scenes:") + QStringLiteral("\n\n") +
                          scenes.join(QStringLiteral("\n\n"));
    }
    return paragraphs.join(QStringLiteral("\n\n"));
}

QString materialNotes(const ImportMaterial& material) {
    QStringList paragraphs;
    for (const QString& each : {material.synopsis, material.notes}) {
        if (!each.trimmed().isEmpty()) {
            paragraphs << each.trimmed();
        }
    }
    return paragraphs.join(QStringLiteral("\n\n"));
}

std::vector<ImportedMaterial> importedMaterials(const std::vector<ImportFile>& files,
                                                const std::vector<editor::ImportKmlOptions>& options) {
    std::vector<ImportedMaterial> materials;
    const editor::ImportKmlOptions none;
    for (size_t i = 0; i < files.size(); ++i) {
        const ImportFile& file = files[i];
        if (!file.isRead() || !file.project) {
            continue;
        }
        const editor::ImportKmlOptions& written = i < options.size() ? options[i] : none;
        for (const ImportMaterial& material : file.project->research) {
            materials.push_back(materialOf(material, *file.document, written));
        }
    }
    return materials;
}

namespace import_plan {

bool readProject(const QString& path, const editor::ScrivenerDraftOptions& options,
                 editor::ImportDocument* document, ImportFile* file) {
    editor::ScrivenerProject project;
    if (!editor::readScrivenerProject(path, &project, &file->problem)) {
        return false;
    }
    auto read = std::make_shared<ImportProject>();
    *document = projectDocument(project, options, read.get());
    file->project = std::move(read);
    return true;
}

}  // namespace import_plan

}  // namespace kalahari::gui
