// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file buffer_commands.cpp
/// @brief Cursor positions in a QTextDocument

#include <kalahari/editor/buffer_commands.h>

#include <kalahari/editor/editor_types.h>

#include <QTextBlock>

namespace kalahari::editor {

// =============================================================================
// Helper Functions
// =============================================================================

int calculateAbsolutePosition(const QTextDocument* document, int blockNumber, int offset)
{
    if (document == nullptr) {
        return 0;
    }

    const QTextBlock block = document->findBlockByNumber(blockNumber);
    if (!block.isValid()) {
        // Return end of document if block doesn't exist
        return document->characterCount() - 1;
    }

    return block.position() + offset;
}

int calculateAbsolutePosition(const QTextDocument* document, const CursorPosition& pos)
{
    return calculateAbsolutePosition(document, pos.paragraph, pos.offset);
}

CursorPosition absoluteToCursorPosition(const QTextDocument* document, int absolutePos)
{
    if (document == nullptr) {
        return CursorPosition{.paragraph = 0, .offset = 0};
    }

    const QTextBlock block = document->findBlock(absolutePos);
    if (!block.isValid()) {
        // Clamp to end of document
        const QTextBlock lastBlock = document->lastBlock();
        return CursorPosition{
            .paragraph = lastBlock.blockNumber(),
            .offset = lastBlock.length() - 1  // -1 for block separator
        };
    }

    return CursorPosition{
        .paragraph = block.blockNumber(),
        .offset = absolutePos - block.position()
    };
}

QTextCursor createCursor(QTextDocument* document, const CursorPosition& pos)
{
    if (document == nullptr) {
        return QTextCursor();
    }

    const int absPos = calculateAbsolutePosition(document, pos);
    QTextCursor cursor(document);
    cursor.setPosition(absPos);
    return cursor;
}

QTextCursor createCursor(QTextDocument* document, const CursorPosition& start, const CursorPosition& end)
{
    if (document == nullptr) {
        return QTextCursor();
    }

    const int startPos = calculateAbsolutePosition(document, start);
    const int endPos = calculateAbsolutePosition(document, end);

    QTextCursor cursor(document);
    cursor.setPosition(startPos);
    cursor.setPosition(endPos, QTextCursor::KeepAnchor);
    return cursor;
}

}  // namespace kalahari::editor
