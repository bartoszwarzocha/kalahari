// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_pages_internal.h
/// @brief The pages of a book: an item of the book and its document, shared by the parts of
///        BookPages (book_pages.cpp, book_pages_items.cpp, book_pages_places.cpp)

#ifndef KALAHARI_EDITOR_DETAIL_BOOK_PAGES_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_BOOK_PAGES_INTERNAL_H

#include <kalahari/editor/book_export.h>
#include <kalahari/editor/book_pages.h>
#include <kalahari/editor/editor_render_pipeline.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/render_context.h>

#include <QImage>
#include <QTextDocument>

#include <algorithm>
#include <cmath>
#include <memory>

namespace kalahari::editor {

/// @brief An item of the book: its document laid out as the page view lays out a text, and
///        its pages in the book
struct BookPages::Item {
    const ExportItem* source = nullptr;            ///< The item of the export
    std::unique_ptr<QTextDocument> document;       ///< Its text, laid out
    KalahariTextDocumentLayout* layout = nullptr;  ///< The document's (it owns it)
    std::unique_ptr<EditorRenderPipeline> pipeline;  ///< Draws its pages
    bool titled = false;  ///< Its title is its first paragraph
    int textStart = 0;    ///< Where its text starts after the title
    int firstPage = 0;    ///< Its first page in the book
    int pages = 1;        ///< Its pages
    bool goesOn = false;  ///< It starts on the last page of the item before it
    QImage picture;       ///< Of a spread: its picture as turned; null: none, or unreadable

    /// @brief Whether the item is a spread (pictures over two pages)
    [[nodiscard]] bool spread() const { return source->kind == ExportItemKind::Spread; }
    /// @brief Whether the item is the table of contents
    [[nodiscard]] bool contents() const { return source->kind == ExportItemKind::Contents; }

    /// @brief The page of the item a point of its document is on (document coordinates)
    [[nodiscard]] int pageOf(double y, double pitch) const {
        return std::clamp(static_cast<int>(std::floor((y + SAME_PLACE) / pitch)), 0,
                          std::max(0, pages - 1));
    }
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_DETAIL_BOOK_PAGES_INTERNAL_H
