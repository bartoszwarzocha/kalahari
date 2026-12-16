// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_styles.cpp
/// @brief The paragraph styles of the open book

#include "kalahari/gui/book_styles.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/gui/kind_names.h"

namespace kalahari::gui {

QList<core::PackageParagraphStyle> baseStyles() {
    return core::ProjectManager::installedBookTypes().paragraphStyles(
        QString::fromLatin1(core::ProjectManager::BASE_PACKAGE));
}

QList<core::PackageParagraphStyle> bookTypeStyles(const core::ProjectManager& book) {
    const core::BookProject* project = book.project();
    QList<core::PackageParagraphStyle> styles;
    if (project != nullptr && project->type.has_value()) {
        styles = core::ProjectManager::installedBookTypes().paragraphStyles(project->type->id);
    }
    // A type the program does not have gives none: the styles every book has
    return styles.isEmpty() ? baseStyles() : styles;
}

editor::ParagraphStyleSet newBookParagraphStyles(const QString& typeId) {
    QList<core::PackageParagraphStyle> styles =
        core::ProjectManager::installedBookTypes().paragraphStyles(typeId);
    if (styles.isEmpty()) {
        styles = baseStyles();
    }
    return editor::ParagraphStyleSet::forBook(styles, {}, programLanguage());
}

editor::ParagraphStyleSet bookParagraphStyles(const core::ProjectManager& book) {
    const core::BookProject* project = book.project();
    return bookParagraphStyles(book, project != nullptr ? project->paragraphStyles
                                                        : QList<core::BookParagraphStyle>());
}

editor::ParagraphStyleSet bookParagraphStyles(const core::ProjectManager& book,
                                              const QList<core::BookParagraphStyle>& entries) {
    return editor::ParagraphStyleSet::forBook(bookTypeStyles(book), entries, programLanguage());
}

}  // namespace kalahari::gui
