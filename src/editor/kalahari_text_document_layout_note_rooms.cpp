// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_note_rooms.cpp
/// @brief KalahariTextDocumentLayout: the notes under a paragraph in the continuous views
///        and the room they take there; the endnotes shown

#include "kalahari/editor/detail/layout_notes_internal.h"

#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_tables.h>

#include <QString>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

using layout_notes::ENDNOTES_GAP_LINES;

std::vector<size_t> KalahariTextDocumentLayout::shownEndnotes() const {
    const size_t own = footnoteNumbers().notes().size();
    const size_t others = m_footnoteContext.otherEndnotes.size();
    const size_t before = std::min(m_footnoteContext.otherEndnotesBefore, others);
    const std::vector<size_t> endnotes =
        m_footnoteContext.endnotesHere
            ? notesBetween(0, std::numeric_limits<int>::max(), NoteKind::Endnote)
            : std::vector<size_t>();
    std::vector<size_t> shown;
    shown.reserve(others + endnotes.size());
    for (size_t i = 0; i < before; ++i) {
        shown.push_back(own + i);
    }
    shown.insert(shown.end(), endnotes.begin(), endnotes.end());
    for (size_t i = before; i < others; ++i) {
        shown.push_back(own + i);
    }
    return shown;
}

std::pair<QString, QString> KalahariTextDocumentLayout::noteKey(size_t index) const {
    const std::vector<NotePlace>& notes = footnoteNumbers().notes();
    if (index < notes.size()) {
        return {notes[index].note.id, QString()};
    }
    const BookEndnote& other = m_footnoteContext.otherEndnotes.at(index - notes.size());
    return {other.id, other.elementId};
}

qreal KalahariTextDocumentLayout::noteRoom(size_t index) const {
    const NoteBox& box = noteBox(index);
    const auto [id, elementId] = noteKey(index);
    const auto own = elementId.isEmpty() ? m_noteRooms.find(id) : m_noteRooms.end();
    return own != m_noteRooms.end() ? std::max(box.height, own->second) : box.height;
}

std::vector<size_t> KalahariTextDocumentLayout::notesBetween(int from, int to,
                                                             NoteKind kind) const {
    const std::vector<NotePlace>& notes = footnoteNumbers().notes();
    const auto first = std::ranges::lower_bound(notes, from, {}, &NotePlace::position);
    std::vector<size_t> found;
    for (auto it = first; it != notes.end() && it->position < to; ++it) {
        if (it->note.kind == kind) {
            found.push_back(static_cast<size_t>(std::distance(notes.begin(), it)));
        }
    }
    return found;
}

std::vector<size_t> KalahariTextDocumentLayout::footnotesUnder(const QTextBlock& block) const {
    if (!block.isValid() || footnoteNumbers().notes().empty()) {
        return {};
    }
    // The notes of a table under its last block: its cells are side by side
    if (const QTextTable* table = tableOf(block)) {
        if (document()->findBlock(table->lastPosition()) != block) {
            return {};
        }
        return notesBetween(table->firstPosition(), table->lastPosition() + 1, NoteKind::Footnote);
    }
    return notesBetween(block.position(), block.position() + block.length(), NoteKind::Footnote);
}

qreal KalahariTextDocumentLayout::askNotesBelow(const QTextBlock& block) const {
    if (m_pageFlow.enabled || !block.isValid() ||
        (footnoteNumbers().notes().empty() && m_footnoteContext.otherEndnotes.empty())) {
        return 0.0;
    }
    qreal room = 0.0;
    const std::vector<size_t> footnotes = footnotesUnder(block);
    if (!footnotes.empty()) {
        room += noteSeparatorRoom() + noteBottomGap();
        for (const size_t index : footnotes) {
            room += noteRoom(index);
        }
    }
    if (block == document()->lastBlock()) {
        const std::vector<size_t> endnotes = shownEndnotes();
        if (!endnotes.empty()) {
            room += std::round(noteMetrics().estimatedLineHeight * ENDNOTES_GAP_LINES) +
                    noteSeparatorRoom() + noteBottomGap();
            for (const size_t index : endnotes) {
                room += noteRoom(index);
            }
        }
    }
    return std::ceil(room);
}

qreal KalahariTextDocumentLayout::notesBelow(int blockNumber) const {
    const auto index = static_cast<size_t>(blockNumber);
    return blockNumber >= 0 && index < m_blockNotesBelow.size() ? m_blockNotesBelow[index] : 0.0;
}

void KalahariTextDocumentLayout::setNoteRoom(const QString& id, qreal height) {
    const auto it = m_noteRooms.find(id);
    if (height <= 0.0) {
        if (it == m_noteRooms.end()) {
            return;
        }
        m_noteRooms.erase(it);
    } else if (it != m_noteRooms.end() && it->second == height) {
        return;
    } else {
        m_noteRooms[id] = height;
    }
    // The block whose room holds it: its paragraph's, a table's last, the last for an endnote
    const std::optional<NotePlace> place = findNote(*document(), id);
    if (!place) {
        return;
    }
    QTextBlock block = place->note.kind == NoteKind::Endnote
                           ? document()->lastBlock()
                           : document()->findBlock(place->position);
    if (const QTextTable* table = tableOf(block)) {
        block = document()->findBlock(table->lastPosition());
    }
    if (block.isValid()) {
        updateSpaceBelow(block.blockNumber(), block.blockNumber());
    }
}

}  // namespace kalahari::editor
