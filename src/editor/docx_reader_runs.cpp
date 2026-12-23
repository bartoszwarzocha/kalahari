// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_runs.cpp
/// @brief Import of a Word document (DOCX): the runs of its paragraphs, their links, changes and
///        comments

#include <kalahari/core/ascii_characters.h>
#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>
#include <kalahari/editor/text_link.h>

#include <QChar>
#include <QLatin1String>
#include <QString>

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

constexpr char16_t NON_BREAKING_HYPHEN = 0x2011;
constexpr char16_t SOFT_HYPHEN = 0x00AD;

/// The character of a symbol (w:sym) of its code; empty for one of the fonts Symbol and
/// Wingdings
QString symbolOf(const Node& symbol) {
    bool ok = false;
    const uint code = symbol.attr("char"_L1).toUInt(&ok, core::HEXADECIMAL_BASE);
    if (!ok || code == 0 || code > std::numeric_limits<char16_t>::max()) {
        return {};
    }
    const auto ch = static_cast<char16_t>(code);
    return ch >= PRIVATE_USE_FIRST && ch <= PRIVATE_USE_LAST ? QString() : QString(QChar(ch));
}

/// The text of an element of a run: its characters, a hyphen, a symbol; std::nullopt: it has
/// none
std::optional<QString> runTextOf(const Node& node) {
    if (node.is("t"_L1) || node.is("delText"_L1)) {
        return node.text;
    }
    if (node.is("noBreakHyphen"_L1)) {
        return QString(QChar(NON_BREAKING_HYPHEN));
    }
    if (node.is("softHyphen"_L1)) {
        return QString(QChar(SOFT_HYPHEN));
    }
    if (node.is("sym"_L1)) {
        return symbolOf(node);
    }
    return std::nullopt;
}

}  // namespace

const Node* inlineContentOf(const Node& node) {
    if (node.is("smartTag"_L1) || node.is("customXml"_L1) || node.is("dir"_L1) ||
        node.is("bdo"_L1)) {
        return &node;
    }
    if (node.is("sdt"_L1)) {
        return node.child("sdtContent"_L1);
    }
    if (node.is("AlternateContent"_L1)) {
        return node.child("Choice"_L1);
    }
    return nullptr;
}

std::optional<ImportRevision> revisionOf(const Node& node) {
    if (node.is("ins"_L1) || node.is("moveTo"_L1)) {
        return ImportRevision::Inserted;
    }
    if (node.is("del"_L1) || node.is("moveFrom"_L1)) {
        return ImportRevision::Deleted;
    }
    return std::nullopt;
}

QString linkTarget(const Relationships& rels, const QString& id, const QString& outer) {
    const Relationship target = rels.value(id);
    return !id.isEmpty() && target.external ? target.target : outer;
}

const Node* rubyBaseOf(const Node& node) {
    return node.is("ruby"_L1) ? node.child("rubyBase"_L1) : nullptr;
}

bool isNoteReference(const Node& node) {
    return node.is("footnoteReference"_L1) || node.is("endnoteReference"_L1);
}

// =============================================================================
// The runs of the paragraphs
// =============================================================================

void RunWriter::addContent(const Node& node, ParagraphState& state,
                           const ImportCharFormat& format) {
    if (const std::optional<QString> text = runTextOf(node)) {
        addText(state, *text, format);
    } else if (node.is("tab"_L1) || node.is("ptab"_L1)) {
        addObject(state, ImportRun::Kind::Tab, format);
    } else if (node.is("br"_L1)) {
        addBreak(node.attr("type"_L1), state, format);
    } else if (node.is("cr"_L1)) {
        addObject(state, ImportRun::Kind::LineBreak, format);
    } else if (node.is("commentReference"_L1) && !state.inNote) {
        pointComment(commentOf(node), state);
    }
}

void RunWriter::addMark(const Node& node, ParagraphState& state) {
    if (node.is("commentRangeStart"_L1) && !state.inNote) {
        startComment(commentOf(node));
    } else if (node.is("commentRangeEnd"_L1) && !state.inNote) {
        endComment(commentOf(node), state);
    } else if (node.is("oMath"_L1) || node.is("oMathPara"_L1)) {
        ++m_document.omissions[ImportOmission::Equation];
    }
}

void RunWriter::addObject(ParagraphState& state, ImportRun::Kind kind,
                          const ImportCharFormat& format, int index) {
    if (inInstruction()) {
        return;
    }
    if (skippingResult()) {
        m_skipped = true;
        return;
    }
    ImportRun run;
    run.kind = kind;
    run.format = format;
    run.index = index;
    run.revision = state.revision;
    addRun(state, std::move(run));
}

void RunWriter::addNote(ParagraphState& state, const ImportCharFormat& format, int note) {
    if (note < 0) {
        return;
    }
    ImportCharFormat noteFormat = format;
    noteFormat.superscript = false;  // the program raises its numbers
    addObject(state, ImportRun::Kind::Note, noteFormat, note);
}

void RunWriter::addRun(ParagraphState& state, ImportRun run) {
    if (state.block == nullptr) {
        return;
    }
    if (!state.inNote) {
        run.annotations = m_activeAnnotations;
        for (const int index : m_activeAnnotations) {
            m_annotationsUsed.insert(index);
        }
    }
    if (run.link.isEmpty()) {
        run.link = !state.link.isEmpty() ? state.link : fieldLink();
    }
    if (!run.link.isEmpty() && !isOpenableLinkAddress(run.link)) {
        run.link.clear();
    }
    state.block->runs.push_back(std::move(run));
}

void RunWriter::addText(ParagraphState& state, const QString& text,
                        const ImportCharFormat& format) {
    if (text.isEmpty() || inInstruction()) {
        return;
    }
    if (skippingResult()) {
        m_skipped = true;
        return;
    }
    ImportRun run;
    run.text = text;
    run.format = format;
    run.revision = state.revision;
    addRun(state, std::move(run));
}

void RunWriter::addBreak(const QString& type, ParagraphState& state,
                         const ImportCharFormat& format) {
    if (type == QLatin1String("page")) {
        if (!skippingResult()) {
            breakPage(state);
        }
    } else if (type != QLatin1String("column")) {
        addObject(state, ImportRun::Kind::LineBreak, format);
    }
}

// =============================================================================
// Comments
// =============================================================================

int RunWriter::commentOf(const Node& node) const {
    return m_comments.value(node.attr("id"_L1), -1);
}

bool RunWriter::isActive(int index) const {
    return std::ranges::find(m_activeAnnotations, index) != m_activeAnnotations.end();
}

void RunWriter::startComment(int index) {
    if (index >= 0 && !isActive(index)) {
        m_activeAnnotations.push_back(index);
    }
}

void RunWriter::endComment(int index, ParagraphState& state) {
    if (index < 0) {
        return;
    }
    std::erase(m_activeAnnotations, index);
    if (!m_annotationsUsed.contains(index) && !m_pointed.contains(index)) {
        // A comment on no text: on its place
        m_pointed.insert(index);
        ImportRun run;
        run.kind = ImportRun::Kind::Annotation;
        run.index = index;
        if (state.block != nullptr) {
            state.block->runs.push_back(run);
        }
    }
}

void RunWriter::pointComment(int index, ParagraphState& state) {
    // The reference of a comment on no text: its place
    if (!isActive(index)) {
        endComment(index, state);
    }
}

}  // namespace kalahari::editor::docx
