// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import.cpp
/// @brief Import of a file into a book: the document's texts and parts, the kinds of their
///        titles and the book's styles of the file's styles

#include <kalahari/editor/book_import.h>

#include "kalahari/editor/detail/docx_style_ids.h"
#include <kalahari/core/text_statistics.h>
#include <kalahari/core/typographic_characters.h>
#include <kalahari/editor/paragraph_styles.h>

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The longest title the start of a paragraph gives a text, in characters
constexpr qsizetype MAX_PARAGRAPH_TITLE = 60;

/// Whether a block is a paragraph with text (not only spaces)
bool hasText(const ImportBlock& block) {
    return block.kind == ImportBlock::Kind::Paragraph && !importPlainText(block).trimmed().isEmpty();
}

/// Whether a block has something of a text: characters, an image, a note, a table
bool hasContent(const ImportBlock& block) {
    if (block.kind == ImportBlock::Kind::Table) {
        return true;
    }
    if (block.kind != ImportBlock::Kind::Paragraph) {
        return false;
    }
    return std::any_of(block.runs.begin(), block.runs.end(), [](const ImportRun& run) {
        return run.kind == ImportRun::Kind::Image || run.kind == ImportRun::Kind::Note ||
               (run.kind == ImportRun::Kind::Text && !run.text.trimmed().isEmpty());
    });
}

/// Change @p blocks and each list of blocks in the cells of their tables with @p change, a list
/// before the lists in its tables; the tables are copies first, as the document they came from
/// may share them
void changeImportLists(std::vector<ImportBlock>& blocks,
                       const std::function<void(std::vector<ImportBlock>&)>& change) {
    std::vector<std::vector<ImportBlock>*> lists{&blocks};
    while (!lists.empty()) {
        std::vector<ImportBlock>& list = *lists.back();
        lists.pop_back();
        change(list);
        for (ImportBlock& block : list) {
            if (!block.table) {
                continue;
            }
            block.table = std::make_shared<ImportTable>(*block.table);
            for (ImportRow& row : block.table->rows) {
                for (ImportCell& cell : row.cells) {
                    lists.push_back(&cell.blocks);
                }
            }
        }
    }
}

/// Visit @p blocks in reading order, the blocks in the cells of a table after the table's block
void forEachImportBlock(std::span<const ImportBlock> blocks,
                        const std::function<void(const ImportBlock&)>& visit) {
    // The blocks still to visit, the next one last
    std::vector<const ImportBlock*> waiting;
    const auto wait = [&waiting](std::span<const ImportBlock> list) {
        for (const ImportBlock& block : std::views::reverse(list)) {
            waiting.push_back(&block);
        }
    };
    wait(blocks);
    while (!waiting.empty()) {
        const ImportBlock& block = *waiting.back();
        waiting.pop_back();
        visit(block);
        if (block.table) {
            for (const ImportRow& row : std::views::reverse(block.table->rows)) {
                for (const ImportCell& cell : std::views::reverse(row.cells)) {
                    wait(cell.blocks);
                }
            }
        }
    }
}

/// The runs of the blocks, also those in tables, without those of one side of the tracked
/// changes; a paragraph of that side goes when nothing of it is left
void resolveChanges(std::vector<ImportBlock>& blocks, ImportRevision dropped) {
    changeImportLists(blocks, [dropped](std::vector<ImportBlock>& list) {
        std::vector<ImportBlock> kept;
        kept.reserve(list.size());
        for (ImportBlock& block : list) {
            std::erase_if(block.runs,
                          [dropped](const ImportRun& run) { return run.revision == dropped; });
            for (ImportRun& run : block.runs) {
                run.revision = ImportRevision::None;
            }
            const bool gone = block.revision == dropped &&
                              block.kind == ImportBlock::Kind::Paragraph && !hasContent(block);
            block.revision = ImportRevision::None;
            if (!gone) {
                kept.push_back(std::move(block));
            }
        }
        list = std::move(kept);
    });
}

/// The text of blocks for the word count: their paragraphs one per line, also those in tables
QString textOf(std::span<const ImportBlock> blocks) {
    QString text;
    forEachImportBlock(blocks, [&text](const ImportBlock& block) {
        if (block.kind == ImportBlock::Kind::Paragraph) {
            text += importPlainText(block) + QLatin1Char('\n');
        }
    });
    return text;
}

/// The words of blocks [from, to) of a document, with those of their notes
int wordsOf(const ImportDocument& document, size_t from, size_t to) {
    const std::span<const ImportBlock> all(document.blocks);
    const size_t end = std::min(to, all.size());
    const size_t start = std::min(from, end);
    const std::span<const ImportBlock> blocks = all.subspan(start, end - start);
    std::vector<int> notes;
    forEachImportBlock(blocks, [&notes](const ImportBlock& block) {
        for (const ImportRun& run : block.runs) {
            if (run.kind == ImportRun::Kind::Note && run.index >= 0) {
                notes.push_back(run.index);
            }
        }
    });
    const core::WordCountRules rules;
    core::TextCounts counts = core::countText(textOf(blocks), rules);
    for (const int note : notes) {
        if (note < static_cast<int>(document.notes.size())) {
            core::addNoteCounts(counts, textOf(document.notes[static_cast<size_t>(note)].paragraphs),
                                rules);
        }
    }
    return counts.words;
}

/// The title of a heading: its text in one line
QString titleOf(const ImportBlock& block) {
    return importPlainText(block).simplified();
}

/// The title the start of a paragraph gives: its first words, at most MAX_PARAGRAPH_TITLE
/// characters, with an ellipsis when it goes on
QString paragraphTitle(const ImportBlock& block) {
    QString text = titleOf(block);
    if (text.size() <= MAX_PARAGRAPH_TITLE) {
        return text;
    }
    qsizetype end = text.lastIndexOf(QLatin1Char(' '), MAX_PARAGRAPH_TITLE);
    if (end <= 0) {
        end = MAX_PARAGRAPH_TITLE;
    }
    while (end > 1 && (text.at(end - 1).isPunct() || text.at(end - 1).isSpace())) {
        --end;  // "tekstu…", not "tekstu,…"
    }
    return text.left(end) + core::ELLIPSIS;
}

/// The level of the heading of a top-level block that has text; 0: none
int levelOf(const ImportDocument& document, const ImportBlock& block) {
    return hasText(block) && block.list < 0 ? document.headingLevelOf(block) : 0;
}

/// A text of blocks [from, to): its title its first heading (not in it when the heading is
/// its title only), else the start of its first paragraph
ImportPiece pieceOf(const ImportDocument& document, size_t from, size_t to, bool headingAsTitle,
                    bool* fromHeading = nullptr) {
    ImportPiece piece;
    if (fromHeading != nullptr) {
        *fromHeading = false;
    }
    piece.from = from;
    piece.to = to;
    for (size_t i = from; i < to; ++i) {
        const ImportBlock& block = document.blocks[i];
        if (!hasContent(block)) {
            continue;
        }
        if (levelOf(document, block) > 0) {
            piece.title = titleOf(block);
            if (headingAsTitle) {
                piece.from = i + 1;
            }
            if (fromHeading != nullptr) {
                *fromHeading = true;
            }
        } else if (hasText(block)) {
            piece.title = paragraphTitle(block);
        }
        break;
    }
    return piece;
}

/// Whether blocks [from, to) of a document have something of a text
bool hasContent(const ImportDocument& document, size_t from, size_t to) {
    for (size_t i = from; i < to && i < document.blocks.size(); ++i) {
        if (hasContent(document.blocks[i])) {
            return true;
        }
    }
    return false;
}

/// The texts between the page breaks (which go), or from each block that starts a text
std::vector<ImportPiece> splitAt(const ImportDocument& document, const SplitOptions& options,
                                 bool pageBreaks) {
    std::vector<ImportPiece> pieces;
    bool firstFromHeading = true;
    const size_t count = document.blocks.size();
    size_t from = 0;
    const auto add = [&](size_t to) {
        if (hasContent(document, from, to)) {
            bool fromHeading = false;
            pieces.push_back(pieceOf(document, from, to, options.headingAsTitle, &fromHeading));
            if (pieces.size() == 1) {
                firstFromHeading = fromHeading;
            }
        }
    };
    for (size_t i = 0; i < count; ++i) {
        const ImportBlock& block = document.blocks[i];
        if (pageBreaks && block.kind == ImportBlock::Kind::PageBreak) {
            add(i);
            from = i + 1;  // the page break goes: a text starts on a new page
        } else if (!pageBreaks && block.startsText && i > from) {
            add(i);
            from = i;
        }
    }
    add(count);
    if (pieces.size() > 1 && !firstFromHeading) {
        pieces.front().beforeTitles = true;  // a title page
    }
    return pieces;
}

/// The texts and parts of a document split at its headings (splitAtHeadings())
class HeadingSplit {
public:
    HeadingSplit(const ImportDocument& document, const SplitOptions& options)
        : m_document(&document),
          m_options(options),
          m_partLevel(options.partLevel != options.textLevel ? options.partLevel : 0) {
        m_text->beforeTitles = true;
    }

    std::vector<ImportPiece> run() {
        const size_t count = m_document->blocks.size();
        for (size_t i = 0; i < count; ++i) {
            const int level = levelOf(*m_document, m_document->blocks[i]);
            if (level == 0) {
                continue;
            }
            if (m_partLevel > 0 && level == m_partLevel) {
                startPart(i);
            } else if (level == m_options.textLevel) {
                close(i);
                start(i, m_inPart);
            }
        }
        close(count);
        if (m_pieces.size() == 1) {
            m_pieces.front().beforeTitles = false;  // no title after it: the whole text, not a title page
        }
        return std::move(m_pieces);
    }

private:
    /// Whether headings of texts come after the heading of a part before the next part
    [[nodiscard]] bool partHasTexts(size_t heading) const {
        for (size_t i = heading + 1; i < m_document->blocks.size(); ++i) {
            const int level = levelOf(*m_document, m_document->blocks[i]);
            if (level == m_options.textLevel) {
                return true;
            }
            if (level == m_partLevel) {
                return false;
            }
        }
        return false;
    }

    /// A part at the heading of one, when texts come in it; else a text
    void startPart(size_t heading) {
        close(heading);
        if (!partHasTexts(heading)) {
            m_inPart = false;
            start(heading, false);
            return;
        }
        ImportPiece part;
        part.part = true;
        part.title = titleOf(m_document->blocks[heading]);
        part.from = heading + 1;
        part.to = heading + 1;
        m_pieces.push_back(part);
        m_inPart = true;
        // The part's text before its first text: a text of the part with its title
        ImportPiece opening;
        opening.title = part.title;
        opening.inPart = true;
        opening.from = heading + 1;
        m_text = opening;
        m_needsContent = true;
    }

    /// The text being read ends before @p to
    void close(size_t to) {
        if (!m_text) {
            return;
        }
        m_text->to = to;
        if (!m_needsContent || hasContent(*m_document, m_text->from, m_text->to)) {
            m_text->words = wordsOf(*m_document, m_text->from, m_text->to);
            m_pieces.push_back(*m_text);
        }
        m_text.reset();
    }

    /// A text starts at its heading
    void start(size_t heading, bool inPart) {
        ImportPiece piece;
        piece.title = titleOf(m_document->blocks[heading]);
        piece.inPart = inPart;
        piece.from = m_options.headingAsTitle ? heading + 1 : heading;
        m_text = piece;
        m_needsContent = false;
    }

    const ImportDocument* m_document;  ///< Not null: the document outlives the split
    SplitOptions m_options;            ///< Where the texts and the parts start
    int m_partLevel;                   ///< The level of the headings of parts; 0: none
    std::vector<ImportPiece> m_pieces;  ///< The texts and parts so far
    /// The text being read, and whether it is kept only with content (the text before the first
    /// title, a part's text before its first text); a text of a heading stays without any
    std::optional<ImportPiece> m_text = ImportPiece();
    bool m_needsContent = true;
    bool m_inPart = false;  ///< The texts are in a part
};

/// The texts and parts at the headings
std::vector<ImportPiece> splitAtHeadings(const ImportDocument& document, const SplitOptions& options) {
    return HeadingSplit(document, options).run();
}

/// The book's style that a style of Word, LibreOffice or Google Docs is, by its name
QString builtInStyleOf(const QString& name) {
    const QString lower = name.trimmed().toLower();
    static const std::array<std::pair<const char*, const char*>, 22> names{{
        {"normal", "normal"},
        {"default paragraph style", "normal"},
        {"default style", "normal"},
        {"standard", "normal"},
        {"text body", "normal"},
        {"body text", "normal"},
        {"body text first indent", "normal"},
        {"first paragraph", "normal"},
        {"list paragraph", "normal"},
        {"no spacing", "normal"},
        {"normalny", "normal"},
        {"title", "heading_1"},
        {"tytuł", "heading_1"},
        {"quote", "quote"},
        {"intense quote", "quote"},
        {"block text", "quote"},
        {"quotations", "quote"},
        {"cytat", "quote"},
        {"caption", "caption"},
        {"footnote text", "footnote"},
        {"endnote text", "footnote"},
        {"plain text", "code"},
    }};
    for (const auto& [word, book] : names) {
        if (lower == QLatin1String(word)) {
            return QString::fromLatin1(book);
        }
    }
    if (lower == QLatin1String("html preformatted") || lower == QLatin1String("preformatted text") ||
        lower == QLatin1String("source code")) {
        return QStringLiteral("code");
    }
    return QString();
}

}  // namespace

// =============================================================================
// The document
// =============================================================================

const ImportStyle* ImportDocument::style(const QString& key) const {
    const auto it = std::find_if(styles.begin(), styles.end(),
                                 [&key](const ImportStyle& style) { return style.key == key; });
    return it == styles.end() ? nullptr : &*it;
}

int ImportDocument::headingLevelOf(const ImportBlock& block) const {
    if (block.headingLevel > 0) {
        return block.headingLevel;
    }
    const ImportStyle* own = style(block.style);
    return own != nullptr ? own->headingLevel : 0;
}

ImportDocument withChangesResolved(const ImportDocument& document, bool reject) {
    ImportDocument resolved = document;
    const ImportRevision dropped = reject ? ImportRevision::Inserted : ImportRevision::Deleted;
    resolveChanges(resolved.blocks, dropped);
    for (ImportNote& note : resolved.notes) {
        resolveChanges(note.paragraphs, dropped);
    }
    return resolved;
}

QString importPlainText(const ImportBlock& block) {
    QString text;
    for (const ImportRun& run : block.runs) {
        switch (run.kind) {
            case ImportRun::Kind::Text:
                text += run.text;
                break;
            case ImportRun::Kind::LineBreak:
            case ImportRun::Kind::Tab:
                text += QLatin1Char(' ');
                break;
            default:
                break;
        }
    }
    return text;
}

// =============================================================================
// Texts and parts
// =============================================================================

std::vector<ImportPiece> splitDocument(const ImportDocument& document, const SplitOptions& options) {
    std::vector<ImportPiece> pieces;
    switch (options.mode) {
        case SplitMode::Headings:
            pieces = splitAtHeadings(document, options);
            break;
        case SplitMode::PageBreaks:
            pieces = splitAt(document, options, true);
            break;
        case SplitMode::Marks:
            pieces = splitAt(document, options, false);
            break;
        case SplitMode::Whole:
            if (hasContent(document, 0, document.blocks.size())) {
                ImportPiece piece = pieceOf(document, 0, document.blocks.size(), options.headingAsTitle);
                if (piece.from == 0 && !document.blocks.empty() && levelOf(document, document.blocks.front()) == 0) {
                    piece.title.clear();  // no heading: the caller names it
                }
                pieces.push_back(piece);
            }
            break;
    }
    for (ImportPiece& piece : pieces) {
        if (!piece.part && piece.words == 0) {
            piece.words = wordsOf(document, piece.from, piece.to);
        }
    }
    return pieces;
}

int importWords(const ImportDocument& document, size_t from, size_t to) {
    return wordsOf(document, from, to);
}

std::map<int, int> headingCounts(const ImportDocument& document) {
    std::map<int, int> counts;
    for (const ImportBlock& block : document.blocks) {
        if (const int level = levelOf(document, block); level > 0) {
            ++counts[level];
        }
    }
    return counts;
}

namespace {

/// How a document without headings is split: at the marks of texts, at its page breaks, or not
SplitMode splitModeWithoutHeadings(const ImportDocument& document) {
    if (std::ranges::any_of(document.blocks,
                            [](const ImportBlock& block) { return block.startsText; })) {
        return SplitMode::Marks;
    }
    return std::ranges::any_of(document.blocks,
                               [](const ImportBlock& block) {
                                   return block.kind == ImportBlock::Kind::PageBreak;
                               })
               ? SplitMode::PageBreaks
               : SplitMode::Whole;
}

/// Whether the one heading of the first level (@p level) is the title of the book over the
/// texts: one of another program that does not name a part
bool titlesBook(const ImportDocument& document, int level) {
    if (document.fromKalahari) {
        return false;
    }
    const auto heading =
        std::ranges::find_if(document.blocks, [&](const ImportBlock& block) {
            return levelOf(document, block) == level;
        });
    return heading != document.blocks.end() && !isPartTitle(titleOf(*heading));
}

/// Whether headings of a level (@p partLevel) are parts: one has a heading of the next level
/// (@p textLevel) under it, in the program's own file or when it names a part
bool hasParts(const ImportDocument& document, int partLevel, int textLevel) {
    const ImportBlock* previous = nullptr;
    for (const ImportBlock& block : document.blocks) {
        const int level = levelOf(document, block);
        if (level == textLevel && previous != nullptr &&
            levelOf(document, *previous) == partLevel &&
            (document.fromKalahari || isPartTitle(titleOf(*previous)))) {
            return true;
        }
        if (level > 0) {
            previous = &block;
        }
    }
    return false;
}

}  // namespace

SplitOptions suggestedSplit(const ImportDocument& document) {
    SplitOptions options;
    const std::map<int, int> counts = headingCounts(document);
    if (counts.empty()) {
        options.mode = splitModeWithoutHeadings(document);
        return options;
    }
    const auto first = counts.begin();
    options.textLevel = first->first;
    const auto second = std::next(first);
    if (second == counts.end()) {
        return options;
    }
    // One heading of the first level: the title of the book over the texts, but a part's
    if (first->second == 1 && titlesBook(document, first->first)) {
        options.textLevel = second->first;
        return options;
    }
    if (hasParts(document, first->first, second->first)) {
        options.partLevel = first->first;
        options.textLevel = second->first;
    }
    return options;
}

QString kindOfTitle(const QString& title, const std::vector<KindTitle>& kinds) {
    const QString text = title.simplified();
    for (const KindTitle& kind : kinds) {
        for (const QString& name : kind.titles) {
            const QString wanted = name.simplified();
            if (wanted.isEmpty() || !text.startsWith(wanted, Qt::CaseInsensitive)) {
                continue;
            }
            if (text.size() == wanted.size() || !text.at(wanted.size()).isLetterOrNumber()) {
                return kind.kind;
            }
        }
    }
    return QString();
}

// =============================================================================
// Styles
// =============================================================================

namespace {

/// The book's style exported to Word as a style of @p id; empty: none
QString exportedStyleOf(const QString& id, const ParagraphStyleSet& book) {
    for (const ParagraphStyle& own : book.styles()) {
        if (exporting::docx::wordStyleId(own.id) == id) {
            return own.id;
        }
    }
    return {};
}

/// The book's style an imported style is: one of its name (or of an id that is its name), a
/// built-in style of its name, a heading of its level; empty: none
QString bookStyleOf(const ImportStyle& style, const ParagraphStyleSet& book) {
    for (const ParagraphStyle& own : book.styles()) {
        if (own.name.compare(style.name, Qt::CaseInsensitive) == 0 ||
            own.id.compare(style.name, Qt::CaseInsensitive) == 0) {
            return own.id;
        }
    }
    QString builtIn = builtInStyleOf(style.name);
    if (!builtIn.isEmpty() && book.contains(builtIn)) {
        return builtIn;
    }
    if (builtIn == QLatin1String("quote") && book.contains(QStringLiteral("block_quote"))) {
        return QStringLiteral("block_quote");
    }
    const QString heading = style.headingLevel > 0 ? headingStyleId(style.headingLevel) : QString();
    return !heading.isEmpty() && book.contains(heading) ? heading : QString();
}

}  // namespace

QString suggestedBookStyle(const ImportDocument& document, const QString& key, const ParagraphStyleSet& book) {
    QSet<QString> seen;
    QString current = key;
    while (!current.isEmpty() && !seen.contains(current)) {
        seen.insert(current);
        if (book.contains(current)) {
            return current;  // the book's own id (Markdown, plain text)
        }
        if (const QString exported = exportedStyleOf(current, book); !exported.isEmpty()) {
            return exported;  // exported from the book
        }
        const ImportStyle* style = document.style(current);
        if (style == nullptr) {
            break;
        }
        if (const QString own = bookStyleOf(*style, book); !own.isEmpty()) {
            return own;
        }
        current = style->basedOn;
    }
    return QStringLiteral("normal");
}

int headingLevelOfStyleName(const QString& name) {
    static const QRegularExpression heading(
        QStringLiteral("^(?:heading|nagłówek|überschrift|titre)\\s*([1-9])$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = heading.match(name.trimmed());
    return match.hasMatch() ? match.captured(1).toInt() : 0;
}

ImportOffsets importOffsetsOf(const ImportDocument& document) {
    return {.notes = static_cast<int>(document.notes.size()),
            .images = static_cast<int>(document.images.size()),
            .annotations = static_cast<int>(document.annotations.size()),
            .lists = static_cast<int>(document.lists.size())};
}

void shiftImportBlock(ImportBlock& block, const ImportOffsets& offsets) {
    if (block.list >= 0) {
        block.list += offsets.lists;
    }
    for (ImportRun& run : block.runs) {
        if (run.index >= 0) {
            switch (run.kind) {
                case ImportRun::Kind::Note:
                    run.index += offsets.notes;
                    break;
                case ImportRun::Kind::Image:
                    run.index += offsets.images;
                    break;
                case ImportRun::Kind::Annotation:
                    run.index += offsets.annotations;
                    break;
                default:
                    break;
            }
        }
        for (int& annotation : run.annotations) {
            annotation += offsets.annotations;
        }
    }
}

void changeImportBlocks(std::vector<ImportBlock>& blocks,
                        const std::function<void(ImportBlock&)>& change) {
    changeImportLists(blocks, [&change](std::vector<ImportBlock>& list) {
        std::ranges::for_each(list, change);
    });
}

}  // namespace kalahari::editor
