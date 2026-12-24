// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_kml.cpp
/// @brief Import of a file into a book: the KML of a text, with the book's styles, the file's
///        formatting it keeps and the cleanups of its text

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/book_import_kml_internal.h"

#include <kalahari/core/page_start.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_import.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QHash>
#include <QLatin1Char>
#include <QSet>
#include <QString>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

using exporting::attribute;
using exporting::xmlEscaped;
using import_kml::formatElements;
using import_kml::isEmptyParagraph;
using import_kml::keptFormat;
using import_kml::merged;
using import_kml::paragraphAttributes;
using import_kml::TextCleaner;

// =============================================================================
// Lists
// =============================================================================

/// The lists open while blocks are written, the innermost last
class KmlLists {
public:
    /// @brief All of them end
    void closeAll(QString& kml) {
        if (!m_open.empty()) {
            m_last = m_list;
        }
        while (!m_open.empty()) {
            closeOne(kml);
        }
    }

    /// @brief Whether lists are open and the first level is of another list than @p list
    [[nodiscard]] bool holdsOtherList(int list) const { return !m_open.empty() && m_list != list; }

    /// @brief Those an item at @p level of @p format is not in end: deeper ones, one of its level
    ///        of another format; the item before it in its list ends
    void closeFor(int level, const ListLevel& format, QString& kml) {
        while (!m_open.empty() && m_open.back().level > level) {
            closeOne(kml);
        }
        if (m_open.empty() || m_open.back().level != level) {
            return;
        }
        if (m_open.back().format != format) {
            closeOne(kml);
        } else if (m_open.back().itemOpen) {
            kml += QStringLiteral("</li>");
            m_open.back().itemOpen = false;
        }
    }

    /// @brief The lists of a list's levels up to @p level open, an item of it at @p level open
    void openItem(const ListDefinition& definition, int list, int level, QString& kml) {
        for (int next = deepest(); next <= level; ++next) {
            const ListLevel& format = definition.levels.at(static_cast<size_t>(next));
            kml += QLatin1Char('<') + kmlListElementOf(format) + listLevelToKml(format, next);
            if (next == 0 && list == m_last) {
                kml += QStringLiteral(" continue=\"true\"");
            }
            kml += QLatin1Char('>');
            m_open.push_back({.level = next, .format = format, .itemOpen = false});
        }
        if (level == 0) {
            m_list = list;
        }
        m_open.back().itemOpen = true;
    }

    /// @brief The level a list's next level would have: one below the innermost open
    [[nodiscard]] int deepest() const { return m_open.empty() ? 0 : m_open.back().level + 1; }

private:
    struct OpenList {
        int level = 0;
        ListLevel format;
        bool itemOpen = false;
    };

    /// The innermost one ends
    void closeOne(QString& kml) {
        if (m_open.back().itemOpen) {
            kml += QStringLiteral("</li>");
        }
        kml += QStringLiteral("</") + kmlListElementOf(m_open.back().format) + QLatin1Char('>');
        m_open.pop_back();
    }

    std::vector<OpenList> m_open;
    int m_list = -1;  ///< The list of the items open at the first level
    int m_last = -1;  ///< The list that ended last
};

// =============================================================================
// Annotations
// =============================================================================

/// The annotations of a text: those its runs name, in the order of their places, with their
/// KML ids
class KmlAnnotations {
public:
    KmlAnnotations(const ImportDocument& document, const ImportKmlOptions& options)
        : m_document(&document), m_options(&options) {}

    /// The annotations of the blocks in the order of their places, also in the cells of their
    /// tables; none without ImportKmlOptions::annotations
    void collect(const std::vector<ImportBlock>& blocks) {
        if (!m_options->annotations) {
            return;
        }
        // The blocks still to read, the next one last: the cells of a table before the blocks
        // after it
        std::vector<const ImportBlock*> waiting;
        pushInReverse(blocks, waiting);
        while (!waiting.empty()) {
            const ImportBlock* block = waiting.back();
            waiting.pop_back();
            for (const ImportRun& run : block->runs) {
                addAnnotations(run);
            }
            if (block->table) {
                pushCellsInReverse(*block->table, waiting);
            }
        }
    }

    /// Whether the text has the annotation @p index of the document
    [[nodiscard]] bool has(int index) const { return m_ids.contains(index); }

    /// The start of the anchor of an annotation, without its end
    [[nodiscard]] QString anchorStart(int annotation) const {
        return QStringLiteral("<anchor") + attribute(QStringLiteral("ref"), m_ids.value(annotation));
    }

    /// The annotations of the text in KML; empty: it has none
    [[nodiscard]] QString kml() const {
        if (m_order.empty()) {
            return {};
        }
        QString kml = QStringLiteral("<annotations>");
        for (const int index : m_order) {
            kml += annotationKml(index);
        }
        return kml + QStringLiteral("</annotations>");
    }

private:
    /// The blocks put on a stack, the first one on its top
    static void pushInReverse(const std::vector<ImportBlock>& blocks,
                              std::vector<const ImportBlock*>& stack) {
        for (const ImportBlock& block : std::views::reverse(blocks)) {
            stack.push_back(&block);
        }
    }

    /// The blocks of the cells of a table put on a stack, those of its first cell on its top
    static void pushCellsInReverse(const ImportTable& table,
                                   std::vector<const ImportBlock*>& stack) {
        for (const ImportRow& row : std::views::reverse(table.rows)) {
            for (const ImportCell& cell : std::views::reverse(row.cells)) {
                pushInReverse(cell.blocks, stack);
            }
        }
    }

    void addAnnotations(const ImportRun& run) {
        for (const int index : run.annotations) {
            addAnnotation(index);
        }
        if (run.kind == ImportRun::Kind::Annotation) {
            addAnnotation(run.index);
        }
    }

    void addAnnotation(int index) {
        if (index >= 0 && std::cmp_less(index, m_document->annotations.size()) &&
            !m_ids.contains(index)) {
            m_ids.insert(index, newAnnotationId());
            m_order.push_back(index);
        }
    }

    [[nodiscard]] QString annotationKml(int index) const {
        const ImportAnnotation& annotation = m_document->annotations[static_cast<size_t>(index)];
        AnnotationKind kind = annotation.kind;
        QString text = annotation.text;
        if (kind == AnnotationKind::Comment) {
            for (const auto& [labelKind, label] : m_options->annotationLabels) {
                const QString word = label.trimmed();
                if (!word.isEmpty() && text.startsWith(word, Qt::CaseInsensitive) && text.size() > word.size() &&
                    text.at(word.size()) == QLatin1Char(':')) {
                    kind = labelKind;
                    text = text.mid(word.size() + 1).trimmed();
                    break;
                }
            }
        }
        QString kml = QStringLiteral("<annotation") + attribute(QStringLiteral("id"), m_ids.value(index)) +
                      attribute(QStringLiteral("kind"), annotationKindName(kind));
        if (!annotation.author.isEmpty()) {
            kml += attribute(QStringLiteral("author"), annotation.author);
        }
        if (annotation.created.isValid()) {
            kml += attribute(QStringLiteral("created"), annotation.created.toUTC().toString(Qt::ISODate));
        }
        if (annotation.done) {
            kml += QStringLiteral(" done=\"true\"");
        }
        return kml + QLatin1Char('>') + xmlEscaped(text) + QStringLiteral("</annotation>");
    }

    const ImportDocument* m_document;   ///< Not null: the document outlives the annotations
    const ImportKmlOptions* m_options;  ///< Not null: so do the options
    QHash<int, QString> m_ids;          ///< The KML id of each annotation of the text
    std::vector<int> m_order;           ///< In the order of their places
};

// =============================================================================
// Runs
// =============================================================================

/// The KML of the runs of the paragraphs of a text: their text, formats and links, the anchors
/// of their annotations, their notes and images
class KmlRuns {
public:
    /// @param cleaner Cleans the paragraphs of the notes
    /// @param annotations The annotations of the text, collected
    KmlRuns(const ImportDocument& document, const ImportKmlOptions& options,
            const TextCleaner& cleaner, const KmlAnnotations& annotations)
        : m_document(&document), m_options(&options), m_cleaner(&cleaner),
          m_annotations(&annotations) {}

    /// The KML of the runs of a paragraph
    QString runsKml(const std::vector<ImportRun>& runs) {
        QString kml;
        for (const ImportRun& run : merged(runs)) {
            kml += runKml(run);
        }
        return kml;
    }

private:
    /// The KML of the runs of a note's paragraph: only its text with emphasis and links, its line
    /// breaks and tabs
    [[nodiscard]] QString noteRunsKml(const std::vector<ImportRun>& runs) const {
        QString kml;
        for (const ImportRun& run : merged(runs)) {
            if (run.kind == ImportRun::Kind::Text) {
                kml += run.text.isEmpty() ? QString() : formattedKml(run, xmlEscaped(run.text), true);
            } else {
                kml += breakKml(run);
            }
        }
        return kml;
    }

    /// A line break or a tab; empty: another run
    static QString breakKml(const ImportRun& run) {
        if (run.kind == ImportRun::Kind::LineBreak) {
            return QStringLiteral("<br/>");
        }
        return run.kind == ImportRun::Kind::Tab ? QStringLiteral("\t") : QString();
    }

    QString runKml(const ImportRun& run) {
        if (run.kind == ImportRun::Kind::LineBreak || run.kind == ImportRun::Kind::Tab) {
            return breakKml(run);
        }
        if (run.kind == ImportRun::Kind::Annotation) {
            return m_annotations->has(run.index) ? m_annotations->anchorStart(run.index) + QStringLiteral("/>")
                                                 : QString();
        }
        const QString content = contentKml(run);
        return content.isEmpty() ? QString() : formattedKml(run, content, false);
    }

    /// The KML of a run's text or object, without its format, link and annotations
    QString contentKml(const ImportRun& run) {
        switch (run.kind) {
            case ImportRun::Kind::Text:
                return xmlEscaped(run.text);
            case ImportRun::Kind::Note:
                return noteKml(run.index);
            case ImportRun::Kind::Image:
                return imageKml(run.index);
            case ImportRun::Kind::Field:
                return fieldKml(run);
            case ImportRun::Kind::CaptionNumber:
                return captionNumberKml(run);
            case ImportRun::Kind::LineBreak:
            case ImportRun::Kind::Tab:
            case ImportRun::Kind::Annotation:
                break;
        }
        return {};
    }

    /// The KML of a field of the text; empty: a field without its type
    static QString fieldKml(const ImportRun& run) {
        return run.text.isEmpty()
                   ? QString()
                   : QStringLiteral("<field") + attribute(QStringLiteral("type"), run.text) +
                         (run.field.isEmpty() ? QString() : attribute(QStringLiteral("format"), run.field)) +
                         QStringLiteral("/>");
    }

    /// The KML of the number of a caption; empty: a number without its label
    static QString captionNumberKml(const ImportRun& run) {
        const QString label = run.text.trimmed();
        return label.isEmpty() ? QString()
                               : QStringLiteral("<caption-number") +
                                     attribute(QStringLiteral("label"), label.left(MAX_CAPTION_LABEL)) +
                                     QStringLiteral("/>");
    }

    /// A run's content in the elements of its format, its link and its annotations
    [[nodiscard]] QString formattedKml(const ImportRun& run, const QString& content, bool inNote) const {
        const auto [open, close] = formatElements(keptFormat(run.format, m_options->formatting, inNote));
        QString kml = open + content + close;
        if (!run.link.isEmpty() && isOpenableLinkAddress(run.link)) {
            kml = QStringLiteral("<a") + attribute(QStringLiteral("href"), run.link) + QLatin1Char('>') + kml +
                  QStringLiteral("</a>");
        }
        if (inNote) {
            return kml;
        }
        for (const int annotation : std::views::reverse(run.annotations)) {
            if (m_annotations->has(annotation)) {
                kml = m_annotations->anchorStart(annotation) + QLatin1Char('>') + kml + QStringLiteral("</anchor>");
            }
        }
        return kml;
    }

    QString noteKml(int index) {
        if (index < 0 || std::cmp_greater_equal(index, m_document->notes.size())) {
            return {};
        }
        const ImportNote& note = m_document->notes[static_cast<size_t>(index)];
        std::vector<ImportBlock> paragraphs = note.paragraphs;
        for (ImportBlock& paragraph : paragraphs) {
            if (paragraph.style.isEmpty()) {
                paragraph.style = QStringLiteral("footnote");
            }
            m_cleaner->cleanParagraph(paragraph);
        }
        std::erase_if(paragraphs, [](const ImportBlock& paragraph) {
            return paragraph.kind != ImportBlock::Kind::Paragraph || isEmptyParagraph(paragraph);
        });
        const QString id = newFootnoteId(m_noteIds);
        m_noteIds.insert(id);
        const QString element = note.endnote ? QStringLiteral("endnote") : QStringLiteral("footnote");
        QString content;
        if (paragraphs.size() == 1) {
            content = noteRunsKml(paragraphs.front().runs);
        } else {
            for (const ImportBlock& paragraph : paragraphs) {
                content += QStringLiteral("<p>") + noteRunsKml(paragraph.runs) + QStringLiteral("</p>");
            }
        }
        return QLatin1Char('<') + element + attribute(QStringLiteral("id"), id) + QLatin1Char('>') + content +
               QStringLiteral("</") + element + QLatin1Char('>');
    }

    [[nodiscard]] QString imageKml(int index) const {
        if (index < 0 || std::cmp_greater_equal(index, m_document->images.size())) {
            return {};
        }
        const ImportImage& image = m_document->images[static_cast<size_t>(index)];
        const QString source = static_cast<size_t>(index) < m_options->imageSources.size()
                                   ? m_options->imageSources[static_cast<size_t>(index)]
                                   : QString();
        if (source.isEmpty()) {
            const QString alt = image.look.alt.trimmed();
            return alt.isEmpty() ? QString() : xmlEscaped(QLatin1Char('[') + alt + QLatin1Char(']'));
        }
        ImageProperties look = image.look;
        look.source = source;
        return editor::imageKml(look);
    }

    const ImportDocument* m_document;       ///< Not null: the document outlives the runs
    const ImportKmlOptions* m_options;      ///< Not null: so do the options
    const TextCleaner* m_cleaner;           ///< Not null: so does the cleaner
    const KmlAnnotations* m_annotations;    ///< Not null: so do the annotations
    QSet<QString> m_noteIds;                ///< The ids of the notes written
};

// =============================================================================
// Blocks
// =============================================================================

/// The KML of the blocks of a text: its paragraphs, lists and tables
class KmlBlocks {
public:
    /// @param runs Writes the runs of the paragraphs
    KmlBlocks(const ImportDocument& document, const ImportKmlOptions& options, KmlRuns& runs)
        : m_document(&document), m_options(&options), m_runs(&runs) {}

    /// The KML of the blocks of the text
    QString blocksKml(const std::vector<ImportBlock>& blocks) {
        return listedKml(blocks, [this](const ImportBlock& block) { return blockKml(block); });
    }

private:
    /// The KML of the blocks of a cell: only its paragraphs and lists, a table in it as its text
    QString cellBlocksKml(const std::vector<ImportBlock>& blocks) {
        return listedKml(blocks, [this](const ImportBlock& block) {
            if (block.kind == ImportBlock::Kind::Paragraph) {
                return paragraphKml(block);
            }
            return block.kind == ImportBlock::Kind::Table && block.table
                       ? tableTextKml(*block.table)
                       : QString();
        });
    }

    /// The KML of blocks: their list items in their lists, the other blocks by @p otherKml
    template <typename OtherKml>
    QString listedKml(const std::vector<ImportBlock>& blocks, const OtherKml& otherKml) {
        QString kml;
        KmlLists lists;
        for (const ImportBlock& block : blocks) {
            if (isListItem(block)) {
                itemKml(block, lists, kml);
            } else {
                lists.closeAll(kml);
                kml += otherKml(block);
            }
        }
        lists.closeAll(kml);
        return kml;
    }

    [[nodiscard]] bool isListItem(const ImportBlock& block) const {
        return block.kind == ImportBlock::Kind::Paragraph && block.list >= 0 &&
               std::cmp_less(block.list, m_document->lists.size());
    }

    /// The KML of a list item, in the lists of its levels
    void itemKml(const ImportBlock& block, KmlLists& lists, QString& kml) {
        const ListDefinition& definition = m_document->lists[static_cast<size_t>(block.list)];
        // Another list at a deeper level is inside the item before it, as Word shows it
        if (block.listLevel == 0 && lists.holdsOtherList(block.list)) {
            lists.closeAll(kml);
        }
        const int level =
            std::clamp(block.listLevel, 0, std::min(lists.deepest(), LIST_LEVELS - 1));
        lists.closeFor(level, definition.levels.at(static_cast<size_t>(level)), kml);
        lists.openItem(definition, block.list, level, kml);
        kml += QStringLiteral("<li") + paragraphAttributes(block, true, *m_options);
        if (block.value) {
            kml += attribute(QStringLiteral("value"),
                             QString::number(std::clamp(*block.value, MIN_LIST_NUMBER, MAX_LIST_NUMBER)));
        }
        if (!block.numbered) {
            kml += QStringLiteral(" numbered=\"false\"");
        }
        kml += QLatin1Char('>') + m_runs->runsKml(block.runs);
    }

    /// A block of the text that is not a list item
    QString blockKml(const ImportBlock& block) {
        switch (block.kind) {
            case ImportBlock::Kind::HorizontalLine:
                return QStringLiteral("<hr/>");
            case ImportBlock::Kind::SceneBreak:
                return QStringLiteral("<scene-break/>");
            case ImportBlock::Kind::PageBreak:
                return QStringLiteral("<page-break/>");
            case ImportBlock::Kind::Table:
                return block.table ? tableKml(*block.table) : QString();
            case ImportBlock::Kind::Paragraph:
                break;
        }
        return paragraphKml(block);
    }

    /// A paragraph, a heading of its style's level
    QString paragraphKml(const ImportBlock& block) {
        const int level = headingLevelOf(block.style);
        const QString element = level > 0 ? QStringLiteral("h%1").arg(level) : QStringLiteral("p");
        return QLatin1Char('<') + element + paragraphAttributes(block, false, *m_options) +
               QLatin1Char('>') + m_runs->runsKml(block.runs) + QStringLiteral("</") + element +
               QLatin1Char('>');
    }

    /// A table of the text
    QString tableKml(const ImportTable& table) {
        if (table.rows.empty()) {
            return {};
        }
        QString kml = QStringLiteral("<table");
        if (!table.align.isEmpty()) {
            kml += attribute(QStringLiteral("align"), table.align);
        }
        kml += QLatin1Char('>') + columnsKml(table.columns);
        bool headerRows = true;
        for (const ImportRow& row : table.rows) {
            headerRows = headerRows && row.header;
            kml += rowKml(row, headerRows);
        }
        return kml + QStringLiteral("</table>");
    }

    /// A table in a cell: its rows of text, its cells separated by tabs
    QString tableTextKml(const ImportTable& table) {
        QString kml;
        for (const ImportRow& row : table.rows) {
            std::vector<ImportRun> runs;
            for (const ImportCell& cell : row.cells) {
                if (&cell != &row.cells.front()) {
                    ImportRun tab;
                    tab.kind = ImportRun::Kind::Tab;
                    runs.push_back(tab);
                }
                appendCellRuns(cell, runs);
            }
            kml += QStringLiteral("<p>") + m_runs->runsKml(runs) + QStringLiteral("</p>");
        }
        return kml;
    }

    /// The runs of the paragraphs of a cell, separated by spaces
    static void appendCellRuns(const ImportCell& cell, std::vector<ImportRun>& runs) {
        for (const ImportBlock& paragraph : cell.blocks) {
            if (&paragraph != &cell.blocks.front()) {
                ImportRun space;
                space.text = QStringLiteral(" ");
                runs.push_back(space);
            }
            runs.insert(runs.end(), paragraph.runs.begin(), paragraph.runs.end());
        }
    }

    /// The columns of a table: their shares of its width; none without widths
    static QString columnsKml(const std::vector<double>& columns) {
        double total = 0.0;
        for (const double width : columns) {
            total += std::max(0.0, width);
        }
        if (!(total > 0.0)) {
            return {};
        }
        QString kml;
        for (const double width : columns) {
            kml += QStringLiteral("<col width=\"") + kmlNumber(std::max(0.0, width) * 100.0 / total) +
                   QStringLiteral("%\"/>");
        }
        return kml;
    }

    /// A row of a table; @p header: of its header rows
    QString rowKml(const ImportRow& row, bool header) {
        QString kml = QStringLiteral("<tr");
        if (row.height > 0.0) {
            kml += attribute(QStringLiteral("height"), kmlLength(row.height));
        }
        kml += QLatin1Char('>');
        const QString element = header ? QStringLiteral("th") : QStringLiteral("td");
        for (const ImportCell& cell : row.cells) {
            kml += cellKml(cell, element);
        }
        return kml + QStringLiteral("</tr>");
    }

    QString cellKml(const ImportCell& cell, const QString& element) {
        QString kml = QLatin1Char('<') + element;
        if (cell.columnSpan > 1) {
            kml += attribute(QStringLiteral("colspan"),
                             QString::number(std::min(cell.columnSpan, MAX_TABLE_SPAN)));
        }
        if (cell.rowSpan > 1) {
            kml += attribute(QStringLiteral("rowspan"),
                             QString::number(std::min(cell.rowSpan, MAX_TABLE_SPAN)));
        }
        if (!cell.valign.isEmpty()) {
            kml += attribute(QStringLiteral("valign"), cell.valign);
        }
        if (!cell.background.isEmpty() && m_options->formatting != ImportFormatting::StylesOnly) {
            kml += attribute(QStringLiteral("background"), cell.background);
        }
        const QString content = cellBlocksKml(cell.blocks);
        return kml + QLatin1Char('>') + (content.isEmpty() ? QStringLiteral("<p></p>") : content) +
               QStringLiteral("</") + element + QLatin1Char('>');
    }

    const ImportDocument* m_document;   ///< Not null: the document outlives the blocks
    const ImportKmlOptions* m_options;  ///< Not null: so do the options
    KmlRuns* m_runs;                    ///< Not null: so do the runs
};

/// The blocks of a piece of a document
std::vector<ImportBlock> blocksOf(const ImportDocument& document, const ImportPiece& piece) {
    std::vector<ImportBlock> blocks;
    for (size_t i = piece.from; i < piece.to && i < document.blocks.size(); ++i) {
        blocks.push_back(document.blocks[i]);
    }
    return blocks;
}

}  // namespace

QString importKml(const ImportDocument& document, const ImportPiece& piece, const ImportKmlOptions& options) {
    if (piece.part) {
        return QStringLiteral("<kml></kml>");
    }
    TextCleaner cleaner(document, options);
    const std::vector<ImportBlock> blocks = cleaner.cleaned(blocksOf(document, piece));
    KmlAnnotations annotations(document, options);
    annotations.collect(blocks);
    KmlRuns runs(document, options, cleaner, annotations);
    const QString body = KmlBlocks(document, options, runs).blocksKml(blocks);
    return QStringLiteral("<kml>") + annotations.kml() + body + QStringLiteral("</kml>");
}

}  // namespace kalahari::editor
