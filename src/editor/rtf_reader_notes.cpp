// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_notes.cpp
/// @brief Import of RTF: the notes and the annotations, and the fields: links, and the
///        comments and footnotes Scrivener links to

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/detail/rtf_reader_internal.h"

#include <QChar>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>

#include <algorithm>
#include <iterator>
#include <map>
#include <utility>
#include <vector>

namespace kalahari::editor::rtf {

namespace {

/// The prefix of Scrivener's links to its comments and footnotes
constexpr QLatin1String LINKED_NOTE("scrivcmt://");

/// The address of a field's instruction HYPERLINK "address" (also with \l "bookmark")
QString linkOfInstruction(const QString& instruction) {
    if (!instruction.startsWith(QLatin1String("HYPERLINK"), Qt::CaseInsensitive)) {
        return {};
    }
    const qsizetype open = instruction.indexOf(QLatin1Char('"'));
    const qsizetype close = open < 0 ? -1 : instruction.indexOf(QLatin1Char('"'), open + 1);
    if (close > open) {
        return instruction.mid(open + 1, close - open - 1).trimmed();
    }
    return instruction.mid(QStringLiteral("HYPERLINK").size()).trimmed();
}

/// Whether a field's instruction is Word's table of contents (the book has its own)
bool isTableOfContents(const QString& instruction) {
    return instruction.startsWith(QLatin1String("TOC"), Qt::CaseInsensitive) &&
           (instruction.size() == 3 || instruction.at(3).isSpace());
}

}  // namespace

void RtfReader::startSink(Sink::Target target, bool scrivener) {
    State& now = state();
    now.destination = Destination::Body;
    now.end = target == Sink::Target::Note ? GroupEnd::Note : GroupEnd::Annotation;
    now.hidden = false;
    now.link.clear();
    now.annotation = -1;
    Sink part;
    part.target = target;
    part.scrivener = scrivener;
    m_sinks.push_back(std::move(part));
}

void RtfReader::endNoteGroup() {
    if (m_sinks.size() <= 1) {
        return;
    }
    Sink& part = sink();
    if (part.scrivener && !part.marker && part.blocks.empty() && part.paragraph.runs.empty()) {
        part.marker = true;
        return;
    }
    endSink();
}

void RtfReader::endMarker(Sink::Target target) {
    if (m_sinks.size() <= 1 || !sink().marker || sink().target != target) {
        return;
    }
    if (!sink().paragraph.runs.empty()) {
        endParagraph();
    }
    endSink();
}

void RtfReader::endSink() {
    Sink part = std::move(m_sinks.back());
    m_sinks.pop_back();
    if (!part.paragraph.runs.empty()) {
        part.blocks.push_back(std::move(part.paragraph));
    }
    if (part.target == Sink::Target::Note) {
        ImportNote note;
        note.endnote = part.endnote;
        note.paragraphs = std::move(part.blocks);
        addNote(std::move(note));
        return;
    }
    QStringList paragraphs;
    for (const ImportBlock& block : part.blocks) {
        if (const QString text = importPlainText(block).trimmed(); !text.isEmpty()) {
            paragraphs << text;
        }
    }
    if (paragraphs.isEmpty()) {
        return;
    }
    ImportAnnotation made;
    made.author = std::exchange(m_annotationAuthor, QString());
    made.text = paragraphs.join(QStringLiteral("\n\n"));
    const auto index = static_cast<int>(m_document.annotations.size());
    m_document.annotations.push_back(std::move(made));
    addRun(ImportRun::Kind::Annotation, index);
}

void RtfReader::addNote(ImportNote note) {
    dropNoteMark(note);
    const auto index = static_cast<int>(m_document.notes.size());
    m_document.notes.push_back(std::move(note));
    addRun(ImportRun::Kind::Note, index);
}

void RtfReader::dropNoteMark(ImportNote& note) {
    if (note.paragraphs.empty()) {
        return;
    }
    std::vector<ImportRun>& runs = note.paragraphs.front().runs;
    while (!runs.empty()) {
        ImportRun& first = runs.front();
        if (first.kind == ImportRun::Kind::Tab) {
            runs.erase(runs.begin());
            continue;
        }
        if (first.kind != ImportRun::Kind::Text) {
            return;
        }
        const auto* const letter =
            std::ranges::find_if(std::as_const(first.text), [](QChar ch) { return !ch.isSpace(); });
        const qsizetype spaces = std::distance(first.text.cbegin(), letter);
        first.text.remove(0, spaces);
        if (!first.text.isEmpty()) {
            return;
        }
        runs.erase(runs.begin());
    }
}

void RtfReader::restoreMarker() {
    Sink part = std::move(m_sinks.back());
    m_sinks.pop_back();
    if (!part.paragraph.runs.empty()) {
        part.blocks.push_back(std::move(part.paragraph));
    }
    for (ImportBlock& block : part.blocks) {
        std::vector<ImportRun>& before = sink().paragraph.runs;
        block.runs.insert(block.runs.begin(), std::make_move_iterator(before.begin()),
                          std::make_move_iterator(before.end()));
        before.clear();
        pushBlock(std::move(block));
    }
}

void RtfReader::startFieldResult(const QString& instruction) {
    State& now = state();
    if (isTableOfContents(instruction)) {
        ++m_document.omissions[ImportOmission::TableOfContents];
        now.destination = Destination::Skip;
        return;
    }
    now.end = GroupEnd::Field;
    const QString link = linkOfInstruction(instruction);
    if (!link.startsWith(LINKED_NOTE, Qt::CaseInsensitive)) {
        if (!link.isEmpty()) {
            now.link = link;
        }
        return;
    }
    const QString id = link.mid(LINKED_NOTE.size());
    const auto it = m_options.linked.constFind(id);
    if (it == m_options.linked.cend()) {
        return;
    }
    if (it->footnote) {
        now.linkedFootnote = id;  // its number after the text it is about
    } else {
        now.annotation = addLinkedComment(*it);
    }
}

int RtfReader::addLinkedComment(const LinkedNote& note) {
    QStringList paragraphs;
    for (const ImportBlock& block : note.paragraphs) {
        if (const QString text = importPlainText(block).trimmed(); !text.isEmpty()) {
            paragraphs << text;
        }
    }
    ImportAnnotation made;
    made.text = paragraphs.join(QStringLiteral("\n\n"));
    const auto index = static_cast<int>(m_document.annotations.size());
    m_document.annotations.push_back(std::move(made));
    return index;
}

void RtfReader::endField(const State& ended) {
    if (ended.linkedFootnote.isEmpty()) {
        return;
    }
    ImportNote note;
    note.paragraphs = m_options.linked.value(ended.linkedFootnote).paragraphs;
    addNote(std::move(note));
}

}  // namespace kalahari::editor::rtf
