// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_cleanups.cpp
/// @brief Import of a file into a book: the cleanups of the text of its paragraphs (white
///        space, scene marks, typography)

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/book_import_kml_internal.h"

#include <kalahari/core/typographic_characters.h>
#include <kalahari/editor/auto_correct.h>
#include <kalahari/editor/book_import.h>
#include <kalahari/editor/paragraph_styles.h>

#include <QChar>
#include <QLatin1String>
#include <QRegularExpression>
#include <QString>
#include <QStringView>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief Whether a run is something of a text: characters other than spaces, or an object
bool hasContent(const ImportRun& run) {
    switch (run.kind) {
        case ImportRun::Kind::Text:
            return std::ranges::any_of(run.text, [](QChar ch) { return !ch.isSpace(); });
        case ImportRun::Kind::LineBreak:
        case ImportRun::Kind::Tab:
        case ImportRun::Kind::Annotation:
            return false;
        default:
            return true;
    }
}

/// @brief The text of a run with its double quotation marks straight, for those of the
///        book's language
QString withStraightQuotes(QString text) {
    for (QChar& ch : text) {
        if (QStringView(u"\u201C\u201D\u201E").contains(ch)) {  // “ ” „
            ch = QLatin1Char('"');
        }
    }
    return text;
}

/// @brief The text of a paragraph as autocorrect reads it, with the run of each character
struct RunsText {
    QString text;                ///< An object of the line is one character
    std::vector<size_t> origin;  ///< The run of each character of the text
};

/// @brief The character that stands for a run other than text in the text autocorrect reads
QChar characterOf(const ImportRun& run) {
    switch (run.kind) {
        case ImportRun::Kind::LineBreak:
            return QChar::LineSeparator;
        case ImportRun::Kind::Tab:
            return QLatin1Char('\t');
        default:
            return QChar::ObjectReplacementCharacter;  // an object of the line
    }
}

/// @brief The text of the runs autocorrect reads
/// @param straightQuotes The double quotation marks straight (autocorrect makes them anew)
RunsText runsText(const std::vector<ImportRun>& runs, bool straightQuotes) {
    RunsText result;
    for (size_t i = 0; i < runs.size(); ++i) {
        const ImportRun& run = runs[i];
        if (run.kind != ImportRun::Kind::Text) {
            result.text += characterOf(run);
            result.origin.push_back(i);
            continue;
        }
        result.text += straightQuotes ? withStraightQuotes(run.text) : run.text;
        result.origin.insert(result.origin.end(), static_cast<size_t>(run.text.size()), i);
    }
    return result;
}

/// @brief The text of a paragraph typed character by character, with the changes of
///        autocorrect, and the run each character came from
class TypedRuns {
public:
    explicit TypedRuns(const std::vector<ImportRun>& runs) : m_runs(&runs) {}

    /// @brief The text typed so far
    [[nodiscard]] const QString& text() const { return m_text; }

    /// @brief Type a character of a run
    void type(QChar ch, size_t run) {
        m_text += ch;
        m_origin.push_back(run);
    }

    /// @brief Make a change of autocorrect; a change never takes an object with it
    void apply(const std::optional<AutoCorrection>& change) {
        if (!change || change->start < 0 || change->end > m_text.size() ||
            change->start > change->end) {
            return;
        }
        const auto first = m_origin.begin() + change->start;
        const auto last = m_origin.begin() + change->end;
        if (std::any_of(first, last, [this](size_t run) { return !isText(run); })) {
            return;
        }
        const size_t run = first != m_origin.end() ? *first : m_origin.back();
        m_text.replace(change->start, change->end - change->start, change->text);
        const auto place = m_origin.erase(first, last);
        m_origin.insert(place, static_cast<size_t>(change->text.size()), run);
    }

    /// @brief The runs again, the characters of the text in the runs they came from
    [[nodiscard]] std::vector<ImportRun> runs() const {
        std::vector<ImportRun> result;
        std::optional<size_t> last;
        for (qsizetype k = 0; k < m_text.size(); ++k) {
            const size_t run = m_origin[static_cast<size_t>(k)];
            if (!isText(run)) {
                result.push_back((*m_runs)[run]);
                last.reset();
                continue;
            }
            if (last != run) {
                ImportRun piece = (*m_runs)[run];
                piece.text.clear();
                result.push_back(std::move(piece));
                last = run;
            }
            result.back().text += m_text.at(k);
        }
        return result;
    }

private:
    /// @brief Whether a run is text (not an object of the line)
    [[nodiscard]] bool isText(size_t run) const {
        return (*m_runs)[run].kind == ImportRun::Kind::Text;
    }

    const std::vector<ImportRun>* m_runs;
    QString m_text;
    std::vector<size_t> m_origin;
};

}  // namespace

namespace import_kml {

namespace {

/// Whether a character is white space at the start of a paragraph
bool isLeadingSpace(QChar ch) {
    return QStringView(u" \t\u00A0\u3000").contains(ch);
}

/// Whether a paragraph is a mark of a scene break alone: "* * *", "***", "#", "⁂", "❦" or the
/// short line the program copies ("───"), with any white space ("*\u2003*\u2003*" of the
/// export)
bool isSceneMarker(const ImportBlock& block) {
    if (block.kind != ImportBlock::Kind::Paragraph || block.list >= 0) {
        return false;
    }
    QString text;
    for (const ImportRun& run : block.runs) {
        if (run.kind == ImportRun::Kind::Text) {
            text += run.text;
        } else if (run.kind != ImportRun::Kind::LineBreak && run.kind != ImportRun::Kind::Tab &&
                   run.kind != ImportRun::Kind::Annotation) {
            return false;
        }
    }
    text.removeIf([](QChar ch) { return ch.isSpace(); });
    static const QRegularExpression marks(
        QStringLiteral("^(?:\\*{3,}|#|\u2042|\u2766|\u2500{3,})$"));
    return marks.match(text).hasMatch();
}

/// The runs without the white space at their start
void removeLeadingSpaces(std::vector<ImportRun>& runs) {
    while (!runs.empty()) {
        ImportRun& run = runs.front();
        if (run.kind == ImportRun::Kind::Tab) {
            runs.erase(runs.begin());
            continue;
        }
        if (run.kind != ImportRun::Kind::Text) {
            return;
        }
        qsizetype spaces = 0;
        while (spaces < run.text.size() && isLeadingSpace(run.text.at(spaces))) {
            ++spaces;
        }
        if (spaces < run.text.size()) {
            run.text.remove(0, spaces);
            return;
        }
        runs.erase(runs.begin());
    }
}

/// The runs with each run of spaces one space
void removeDoubleSpaces(std::vector<ImportRun>& runs) {
    bool afterSpace = false;
    for (ImportRun& run : runs) {
        if (run.kind == ImportRun::Kind::Annotation) {
            continue;
        }
        if (run.kind != ImportRun::Kind::Text) {
            afterSpace = false;
            continue;
        }
        QString text;
        text.reserve(run.text.size());
        for (const QChar ch : run.text) {
            const bool space = ch == QLatin1Char(' ');
            if (!(space && afterSpace)) {
                text += ch;
            }
            afterSpace = space;
        }
        run.text = text;
    }
    std::erase_if(runs, [](const ImportRun& run) {
        return run.kind == ImportRun::Kind::Text && run.text.isEmpty();
    });
}

/// What autocorrect changes in an imported text: only the typography
AutoCorrectOptions typographyOptions(AutoCorrectOptions options) {
    options.replacements.clear();
    options.sentenceCapitals = false;
    options.twoInitialCapitals = false;
    options.capsLock = false;
    options.links = false;
    options.sceneBreak = false;
    options.horizontalRule = false;
    options.bulletedLists = false;
    options.numberedLists = false;
    return options;
}

/// The runs with the quotation marks, apostrophes, dashes and ellipses autocorrect makes, as if
/// the paragraph were typed; the double quotation marks of another language (“…”) become
/// those of the book's
std::vector<ImportRun> withTypography(const std::vector<ImportRun>& runs,
                                      const AutoCorrectOptions& options,
                                      const QuoteMarks& marks) {
    const RunsText read = runsText(runs, options.quotes);
    TypedRuns typed(runs);
    const auto quoteMarks = [&marks]() { return marks; };
    for (qsizetype k = 0; k < read.text.size(); ++k) {
        const QChar ch = read.text.at(k);
        const size_t run = read.origin[static_cast<size_t>(k)];
        typed.type(ch, run);
        if (runs[run].kind == ImportRun::Kind::Text && startsAutoCorrection(ch)) {
            typed.apply(autoCorrection(typed.text(), options, quoteMarks));
        }
    }
    // Enter at the end of the paragraph: its last word ("1939--1945")
    if (!typed.text().isEmpty()) {
        typed.apply(autoCorrectionAtParagraphEnd(typed.text(), options));
    }
    return typed.runs();
}

/// A block of a scene break
ImportBlock sceneBreak() {
    ImportBlock block;
    block.kind = ImportBlock::Kind::SceneBreak;
    return block;
}

/// Whether empty paragraphs (EmptyParagraphs::SceneBreak) before a block are a scene break: after
/// another block, not after or before a break
bool breaksScene(const std::vector<ImportBlock>& before, const ImportBlock& block) {
    return !before.empty() && before.back().kind != ImportBlock::Kind::SceneBreak &&
           block.kind != ImportBlock::Kind::SceneBreak &&
           block.kind != ImportBlock::Kind::PageBreak;
}

/// The page breaks at the start and the end of a text left out: a text starts on a new page and
/// the next one too
void removeOuterPageBreaks(std::vector<ImportBlock>& blocks) {
    const auto pageBreak = [](const ImportBlock& block) {
        return block.kind == ImportBlock::Kind::PageBreak;
    };
    const auto first = std::ranges::find_if_not(blocks, pageBreak);
    blocks.erase(blocks.begin(), first);
    while (!blocks.empty() && pageBreak(blocks.back())) {
        blocks.pop_back();
    }
}

}  // namespace

bool isEmptyParagraph(const ImportBlock& block) {
    return block.kind == ImportBlock::Kind::Paragraph &&
           std::ranges::none_of(block.runs, hasContent);
}

TextCleaner::TextCleaner(const ImportDocument& document, const ImportKmlOptions& options)
    : m_document(&document),
      m_options(&options),
      m_typography(typographyOptions(options.cleanup.autoCorrect)) {}

std::vector<ImportBlock> TextCleaner::cleaned(std::vector<ImportBlock> blocks) {
    const ImportCleanup& cleanup = m_options->cleanup;
    std::vector<ImportBlock> result;
    result.reserve(blocks.size());
    bool pendingScene = false;  // empty paragraphs before (EmptyParagraphs::SceneBreak)
    for (ImportBlock& block : blocks) {
        if (block.kind == ImportBlock::Kind::Table) {
            cleanTable(block);
        } else {
            cleanTextBlock(block, true);
        }
        if (cleanup.empty != EmptyParagraphs::Keep && isEmptyParagraph(block)) {
            pendingScene = pendingScene || cleanup.empty == EmptyParagraphs::SceneBreak;
            continue;
        }
        if (pendingScene && breaksScene(result, block)) {
            result.push_back(sceneBreak());
        }
        pendingScene = false;
        result.push_back(std::move(block));
    }
    removeOuterPageBreaks(result);
    return result;
}

void TextCleaner::cleanTable(ImportBlock& block) {
    // The tables still to clean: those in the cells of a table after it, each one a copy
    std::vector<ImportBlock*> tables{&block};
    while (!tables.empty()) {
        ImportBlock* current = tables.back();
        tables.pop_back();
        if (!current->table) {
            continue;
        }
        auto table = std::make_shared<ImportTable>(*current->table);
        for (ImportRow& row : table->rows) {
            for (ImportCell& cell : row.cells) {
                cleanCell(cell, tables);
            }
        }
        current->table = std::move(table);
    }
}

void TextCleaner::cleanCell(ImportCell& cell, std::vector<ImportBlock*>& tables) {
    for (ImportBlock& block : cell.blocks) {
        if (block.kind == ImportBlock::Kind::Table) {
            tables.push_back(&block);
        } else {
            cleanTextBlock(block, false);
        }
    }
}

void TextCleaner::cleanTextBlock(ImportBlock& block, bool topLevel) {
    if (block.kind != ImportBlock::Kind::Paragraph) {
        return;
    }
    block.style = bookStyleOf(block);  // from here on the book's
    if (!isCode(block.style)) {
        cleanParagraph(block);
    }
    if (topLevel && m_options->cleanup.sceneMarkers && isSceneMarker(block)) {
        block = sceneBreak();
    }
}

void TextCleaner::cleanParagraph(ImportBlock& block) const {
    const ImportCleanup& cleanup = m_options->cleanup;
    if (cleanup.leadingSpaces) {
        removeLeadingSpaces(block.runs);
    }
    if (cleanup.doubleSpaces) {
        removeDoubleSpaces(block.runs);
    }
    if (cleanup.typography) {
        block.runs = withTypography(block.runs, m_typography, cleanup.quoteMarks);
    }
    if (isDialogue(block)) {
        block.style = QStringLiteral("dialogue");
    }
}

QString TextCleaner::bookStyleOf(const ImportBlock& block) {
    QString style;
    const bool chosen = m_options->styles.contains(block.style);
    if (chosen) {
        style = m_options->styles.value(block.style);
    } else if (!block.style.isEmpty()) {
        auto it = m_suggested.find(block.style);
        if (it == m_suggested.end()) {
            it = m_suggested.insert(block.style,
                                    suggestedBookStyle(*m_document, block.style, m_options->bookStyles));
        }
        style = it.value();
    }
    if (style.isEmpty()) {
        style = QStringLiteral("normal");  // a style the book lacks is kept and shown as Normal
    }
    // A paragraph that is a heading of its own (its outline level)
    if (!chosen && block.headingLevel > 0 &&
        exporting::headingLevelOfStyle(m_options->bookStyles, style) == 0) {
        style = headingStyleId(block.headingLevel);
    }
    return style;
}

bool TextCleaner::isCode(const QString& style) const {
    return exporting::isStyleBasedOn(m_options->bookStyles, style, QStringLiteral("code"));
}

bool TextCleaner::isDialogue(const ImportBlock& block) const {
    if (!m_options->dialogueStyle || block.style != QLatin1String("normal") || block.list >= 0 ||
        !m_options->bookStyles.contains(QStringLiteral("dialogue"))) {
        return false;
    }
    // A dash (— or –) at its start, after its white space
    const QString text = importPlainText(block);
    const auto* const first = std::ranges::find_if_not(text, isLeadingSpace);
    return first != text.end() && (*first == core::EM_DASH || *first == core::EN_DASH);
}

}  // namespace import_kml

}  // namespace kalahari::editor
