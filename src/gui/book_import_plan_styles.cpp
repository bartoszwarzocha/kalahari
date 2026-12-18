// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_plan_styles.cpp
/// @brief The styles of an import: those of the files, and the new styles of the book made of
///        them

#include "kalahari/core/book_project.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/gui/book_import_plan.h"

#include <QHash>
#include <QLatin1String>
#include <QList>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// Whether two names of styles are the same, in any letter case
bool sameName(const QString& a, const QString& b) {
    return a.compare(b, Qt::CaseInsensitive) == 0;
}

/// The name of a style of a file: its own, else its key
QString nameOf(const editor::ImportStyle& style) {
    return style.name.isEmpty() ? style.key : style.name;
}

/// The style of @p styles named @p name, in any letter case, or their end
template <typename Styles>
auto named(Styles& styles, const QString& name) {
    return std::ranges::find_if(
        styles, [&name](const ImportFileStyle& each) { return sameName(each.name, name); });
}

/// The document of the files that has the style @p style, or nullptr
const editor::ImportDocument* documentOf(const std::vector<ImportFile>& files,
                                         const ImportFileStyle& style) {
    for (const ImportFile& file : files) {
        if (file.isRead() && file.document->style(style.key) == style.style) {
            return file.document.get();
        }
    }
    return nullptr;
}

}  // namespace

std::vector<ImportFileStyle> importFileStyles(const std::vector<ImportFile>& files) {
    std::vector<ImportFileStyle> styles;
    for (const ImportFile& file : files) {
        if (!file.isRead()) {
            continue;
        }
        for (const editor::ImportStyle& style : file.document->styles) {
            if (style.paragraphs <= 0) {
                continue;
            }
            const QString name = nameOf(style);
            if (const auto same = named(styles, name); same != styles.end()) {
                same->paragraphs += style.paragraphs;
            } else {
                styles.push_back({.key = style.key,
                                  .name = name,
                                  .paragraphs = style.paragraphs,
                                  .style = &style});
            }
        }
    }
    return styles;
}

QString newStyleId(const QString& name, const QStringList& taken) {
    return editor::paragraphStyleIdFor(name, taken, QStringLiteral("imported_"));
}

QList<core::BookParagraphStyle> newBookStyles(const std::vector<ImportFile>& files,
                                              QHash<QString, QString>* mapping,
                                              const editor::ParagraphStyleSet& book) {
    QList<core::BookParagraphStyle> made;
    if (mapping == nullptr) {
        return made;
    }
    QStringList taken;
    for (const editor::ParagraphStyle& style : book.styles()) {
        taken << style.id;
    }
    const std::vector<ImportFileStyle> styles = importFileStyles(files);
    // In the order of the names, so the same choices make the same ids
    QStringList names = mapping->keys();
    names.sort(Qt::CaseInsensitive);
    for (const QString& name : std::as_const(names)) {
        const auto it = mapping->find(name);
        if (!it.value().startsWith(QLatin1String(NEW_STYLE_PREFIX))) {
            continue;
        }
        const auto style = named(styles, name);
        const editor::ImportDocument* document =
            style != styles.cend() ? documentOf(files, *style) : nullptr;
        if (document == nullptr) {
            it.value() = QString();  // a style no file has: the suggestion
            continue;
        }
        core::BookParagraphStyle entry;
        entry.id = newStyleId(style->name, taken);
        entry.name = style->name;
        entry.baseStyle = editor::suggestedBookStyle(*document, style->key, book);
        entry.properties = style->style->properties;
        taken << entry.id;
        made.append(entry);
        it.value() = entry.id;
    }
    return made;
}

QHash<QString, QString> fileMapping(const editor::ImportDocument& document,
                                    const QHash<QString, QString>& byName) {
    QHash<QString, QString> mapping;
    for (const editor::ImportStyle& style : document.styles) {
        const QString name = nameOf(style);
        for (auto it = byName.cbegin(); it != byName.cend(); ++it) {
            if (sameName(it.key(), name) && !it.value().isEmpty()) {
                mapping.insert(style.key, it.value());
                break;
            }
        }
    }
    return mapping;
}

}  // namespace kalahari::gui
