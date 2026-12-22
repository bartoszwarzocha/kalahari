// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_pages_places.cpp
/// @brief The pages of a book: where the headings, the images, the links and the annotations
///        are on them

#include <kalahari/editor/book_pages.h>

#include "kalahari/editor/detail/book_pages_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_tables.h>

#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextLayout>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief The box of the character at a position, on its line (document coordinates)
std::optional<QRectF> characterBox(const QTextDocument& document,
                                   const KalahariTextDocumentLayout& layout, int position) {
    const QTextBlock block = document.findBlock(position);
    QTextLayout* lines = KalahariTextDocumentLayout::blockLayout(block);
    if (lines == nullptr || lines->lineCount() == 0) {
        return std::nullopt;
    }
    const int offset = std::clamp(position - block.position(), 0, std::max(0, block.length() - 1));
    const QTextLine line = lines->lineForTextPosition(offset);
    if (!line.isValid()) {
        return std::nullopt;
    }
    const double left = line.cursorToX(offset);
    const double right = line.cursorToX(std::min(offset + 1, line.textStart() + line.textLength()));
    return QRectF(std::min(left, right), layout.blockY(block.blockNumber()) + line.y(),
                  std::max(1.0, std::abs(right - left)), line.height());
}

}  // namespace

/// @brief collect(): the places of the headings, the counts of the images, the links of the
///        cross-references and of the lines of the tables of contents, the comments
class BookPages::Collector {
public:
    explicit Collector(BookPages& pages)
        : m_pages(&pages), m_toPoints(POINTS_PER_INCH / pages.m_dpi) {}

    void run();

private:
    /// @brief A cross-reference to a caption's number: where it is and its target
    struct Reference {
        PagePlace from;
        QRectF rect;
        QString target;
    };

    /// @brief The headings where their first lines are
    void placeHeadings();

    /// @brief Of a spread: its picture, and its caption on its right page (a cross-reference
    ///        goes there)
    void collectSpread(const Item& item);

    /// @brief Of a text: its images, the numbers of its captions and its cross-references,
    ///        its annotations
    void collectText(const Item& item);

    /// @brief An image, a caption's number or a cross-reference of a fragment of a text
    void collectObject(const Item& item, const QTextFragment& fragment);

    /// @brief The annotations of a text as comments
    void collectComments(const Item& item);

    /// @brief The cross-references go to the numbers of their captions
    void linkReferences();

    /// @brief The lines of a table of contents go to their headings
    void linkContents(const Item& item);

    BookPages* m_pages;                       ///< Not null: the pages outlive the collector
    double m_toPoints;                        ///< Points of a document unit
    std::map<QString, PagePlace> m_captions;  ///< The numbers of the captions, by their ids
    std::vector<Reference> m_references;      ///< The cross-references, to their captions
};

void BookPages::Collector::run() {
    m_pages->m_links.clear();
    m_pages->m_comments.clear();
    m_pages->m_images = 0;
    m_pages->m_missingImages = 0;
    placeHeadings();
    for (const std::unique_ptr<Item>& item : m_pages->m_items) {
        if (item->spread()) {
            collectSpread(*item);
        } else {
            collectText(*item);
        }
    }
    if (!m_pages->m_options.links) {
        return;
    }
    linkReferences();
    for (const std::unique_ptr<Item>& item : m_pages->m_items) {
        if (item->contents()) {
            linkContents(*item);
        }
    }
}

void BookPages::Collector::placeHeadings() {
    std::vector<PageHeading>& headings = m_pages->m_headings;
    for (size_t i = 0; i < headings.size(); ++i) {
        const auto [index, number] = m_pages->m_headingBlocks[i];
        const Item& item = *m_pages->m_items[index];
        if (item.spread()) {
            headings[i].place = PagePlace{.page = item.firstPage, .point = QPointF()};  // its left
            continue;
        }
        const QTextBlock block = item.document->findBlockByNumber(number);
        QTextLayout* lines = KalahariTextDocumentLayout::blockLayout(block);
        const double top =
            item.layout->blockY(number) +
            (lines != nullptr && lines->lineCount() > 0 ? lines->lineAt(0).y() : 0.0);
        headings[i].place = m_pages->placeOf(item, QPointF(0.0, top));
    }
}

void BookPages::Collector::collectSpread(const Item& item) {
    if (!item.source->spread.picture.isEmpty()) {
        ++m_pages->m_images;
        if (item.picture.isNull()) {
            ++m_pages->m_missingImages;
        }
    }
    if (item.source->spreadCaption && !item.source->spreadLabel.trimmed().isEmpty()) {
        m_captions.emplace(spreadCaptionId(item.source->elementId),
                           PagePlace{.page = item.firstPage + 1, .point = QPointF()});
    }
}

void BookPages::Collector::collectText(const Item& item) {
    const QTextDocument& document = *item.document;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (fragment.isValid() &&
                fragment.text().contains(QChar::ObjectReplacementCharacter)) {
                collectObject(item, fragment);
            }
        }
    }
    if (m_pages->m_book.annotationsAsComments) {
        collectComments(item);
    }
}

void BookPages::Collector::collectObject(const Item& item, const QTextFragment& fragment) {
    const QTextCharFormat format = fragment.charFormat();
    if (const std::optional<ImageProperties> image = imageOf(format)) {
        ++m_pages->m_images;
        if (item.layout->isImageMissing(*image)) {
            ++m_pages->m_missingImages;
        }
        return;
    }
    const std::optional<QRectF> box =
        characterBox(*item.document, *item.layout, fragment.position());
    if (!box) {
        return;
    }
    if (const std::optional<CaptionNumberField> number = captionNumberOf(format)) {
        m_captions.emplace(number->id, m_pages->placeOf(item, box->topLeft()));
    } else if (const std::optional<CrossReference> reference = crossReferenceOf(format);
               reference && reference->link) {
        const PagePlace from = m_pages->placeOf(item, box->topLeft());
        m_references.push_back(
            {.from = from,
             .rect = QRectF(from.point, box->size() * m_toPoints),
             .target = reference->target});
    }
}

void BookPages::Collector::collectComments(const Item& item) {
    for (const AnnotationPlace& place : annotationsIn(*item.document)) {
        if (const std::optional<QRectF> box =
                characterBox(*item.document, *item.layout, place.start)) {
            const PagePlace at = m_pages->placeOf(item, box->topLeft());
            m_pages->m_comments.push_back(
                PageComment{.page = at.page, .point = at.point, .annotation = place.annotation});
        }
    }
}

void BookPages::Collector::linkReferences() {
    for (const Reference& reference : m_references) {
        const auto target = m_captions.find(reference.target);
        if (target != m_captions.end()) {
            m_pages->m_links.push_back(PageLink{
                .page = reference.from.page, .rect = reference.rect, .target = target->second});
        }
    }
}

void BookPages::Collector::linkContents(const Item& item) {
    QTextTable* table = nullptr;
    for (QTextBlock block = item.document->findBlock(item.textStart); block.isValid() && (table == nullptr);
         block = block.next()) {
        table = tableOf(block);
    }
    if (table == nullptr) {
        return;
    }
    const std::vector<PageHeading>& headings = m_pages->m_headings;
    const double width = m_pages->m_context.computed.textWidth * m_toPoints;
    for (int row = 0; row < table->rows() && static_cast<size_t>(row) < headings.size(); ++row) {
        const QTextBlock cell = item.document->findBlock(table->cellAt(row, 0).firstPosition());
        const QRectF rect = item.layout->blockBoundingRect(cell);
        const PagePlace from = m_pages->placeOf(item, rect.topLeft());
        m_pages->m_links.push_back(PageLink{.page = from.page,
                                           .rect = QRectF(from.point, QSizeF(width, rect.height() * m_toPoints)),
                                           .target = headings[static_cast<size_t>(row)].place});
    }
}

// =============================================================================
// The places on the pages
// =============================================================================

void BookPages::collect() {
    Collector(*this).run();
}

PagePlace BookPages::placeOf(const Item& item, const QPointF& point) const {
    const int itemPage = item.pageOf(point.y(), m_pitch);
    PagePlace place;
    place.page = item.firstPage + itemPage;
    const double toPoints = POINTS_PER_INCH / m_dpi;
    place.point =
        QPointF((leftMarginOf(place.page) + point.x()) * toPoints,
                (m_context.computed.marginTop + point.y() - (itemPage * m_pitch)) * toPoints);
    return place;
}

int BookPages::pageAt(const QString& elementId, int position) const {
    for (const std::unique_ptr<Item>& owned : m_items) {
        const Item& item = *owned;
        const bool same =
            elementId.isEmpty() ? m_items.size() == 1 : item.source->elementId == elementId;
        if (same && item.spread()) {
            return item.firstPage;
        }
        if (!same || item.source->kind != ExportItemKind::Text || !item.document) {
            continue;
        }
        const int last = std::max(0, item.document->characterCount() - 1);
        const std::optional<QRectF> box = characterBox(
            *item.document, *item.layout, std::clamp(item.textStart + position, 0, last));
        return box ? placeOf(item, box->topLeft()).page : item.firstPage;
    }
    return -1;
}

}  // namespace kalahari::editor
