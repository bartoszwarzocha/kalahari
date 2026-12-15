// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_paragraphs.cpp
/// @brief Import of a Word document (DOCX): the properties of its paragraphs, their blocks and
///        page breaks

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>

#include <QLatin1String>
#include <QString>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// The change of a paragraph's mark of its w:rPr (nullptr: none)
ImportRevision markRevisionOf(const Node* mark) {
    if (mark == nullptr) {
        return ImportRevision::None;
    }
    if (mark->child("del"_L1) != nullptr || mark->child("moveFrom"_L1) != nullptr) {
        return ImportRevision::Deleted;
    }
    if (mark->child("ins"_L1) != nullptr || mark->child("moveTo"_L1) != nullptr) {
        return ImportRevision::Inserted;
    }
    return ImportRevision::None;
}

/// Whether a line is below a paragraph of its w:pBdr (nullptr: none)
bool hasBottomBorder(const Node* borders) {
    const Node* bottom = borders != nullptr ? borders->child("bottom"_L1) : nullptr;
    if (bottom == nullptr) {
        return false;
    }
    const QString line = bottom->attr("val"_L1);
    return line != QLatin1String("none") && line != QLatin1String("nil");
}

/// Whether a section of its w:sectPr starts on a new page
bool breaksPage(const Node& section) {
    const QString type = section.value("type"_L1);
    return type.isEmpty() || type == QLatin1String("nextPage") ||
           type == QLatin1String("oddPage") || type == QLatin1String("evenPage");
}

/// Whether a block has text other than white space or an object
bool hasAnyContent(const ImportBlock& block) {
    return std::ranges::any_of(block.runs, [](const ImportRun& run) {
        return run.kind != ImportRun::Kind::Text || !run.text.trimmed().isEmpty();
    });
}

}  // namespace

ParagraphProperties paragraphPropertiesOf(const Node* properties, const QString& defaultStyle) {
    ParagraphProperties result;
    result.model.style = defaultStyle;
    if (properties == nullptr) {
        return result;
    }
    if (const QString style = properties->value("pStyle"_L1); !style.isEmpty()) {
        result.model.style = style;
    }
    result.model.align = alignmentOf(properties->value("jc"_L1));
    result.model.headingLevel = std::max(0, outlineOf(*properties));
    result.model.own = ownFormatOf(*properties);
    result.model.revision = markRevisionOf(properties->child("rPr"_L1));
    if (const Node* numbering = properties->child("numPr"_L1)) {
        result.numbering = numberingOf(*numbering);
    }
    result.pageBreakBefore = isOn(properties->child("pageBreakBefore"_L1));
    result.bottomBorder = hasBottomBorder(properties->child("pBdr"_L1));
    result.sideIndents = result.model.own.leftIndent.value_or(0.0) > 0.0 &&
                         result.model.own.rightIndent.value_or(0.0) > 0.0;
    result.section = properties->child("sectPr"_L1);
    result.sectionBreak = result.section != nullptr && breaksPage(*result.section);
    if (result.model.revision != ImportRevision::None) {
        ++result.trackedChanges;
    }
    if (properties->child("pPrChange"_L1) != nullptr) {
        ++result.trackedChanges;
    }
    return result;
}

bool hasAnyContent(const std::vector<ImportBlock>& blocks, size_t first) {
    return std::ranges::any_of(blocks | std::views::drop(first),
                               [](const ImportBlock& block) { return hasAnyContent(block); });
}

void addPageBreak(std::vector<ImportBlock>& blocks) {
    if (!blocks.empty() && blocks.back().kind == ImportBlock::Kind::PageBreak) {
        return;
    }
    ImportBlock block;
    block.kind = ImportBlock::Kind::PageBreak;
    blocks.push_back(std::move(block));
}

void startBlock(ParagraphState& state) {
    state.blocks->push_back(state.model);
    state.block = &state.blocks->back();
}

void breakPage(ParagraphState& state) {
    if (state.inNote) {
        return;
    }
    if (state.block == &state.blocks->back() &&
        state.block->kind == ImportBlock::Kind::Paragraph && state.block->runs.empty()) {
        state.blocks->pop_back();
        state.block = nullptr;
    }
    addPageBreak(*state.blocks);
    state.model.numbered = false;
    state.model.value.reset();
    startBlock(state);
}

bool finishParagraph(std::vector<ImportBlock>& blocks, size_t first,
                     const ParagraphProperties& properties, bool horizontalRule) {
    const auto isEmptyParagraph = [](const ImportBlock& block) {
        return block.kind == ImportBlock::Kind::Paragraph && block.runs.empty();
    };
    // A page break at the end of a paragraph takes the paragraph's mark with it, as Word
    // shows it
    if (blocks.size() > first + 1 && isEmptyParagraph(blocks.back()) &&
        blocks[blocks.size() - 2].kind == ImportBlock::Kind::PageBreak) {
        blocks.pop_back();
    }
    if (!(properties.bottomBorder || horizontalRule) || blocks.size() != first + 1 ||
        blocks.back().kind != ImportBlock::Kind::Paragraph || hasAnyContent(blocks.back())) {
        return true;
    }
    blocks.back() = ImportBlock();
    blocks.back().kind = properties.bottomBorder && properties.sideIndents
                             ? ImportBlock::Kind::SceneBreak
                             : ImportBlock::Kind::HorizontalLine;
    return false;
}

}  // namespace kalahari::editor::docx
