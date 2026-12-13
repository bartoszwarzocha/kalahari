// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file pasted_content.h
/// @brief Pasted content put into a document, for the BookEditor sources (not part of the
///        editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_PASTED_CONTENT_H
#define KALAHARI_EDITOR_DETAIL_PASTED_CONTENT_H

#include <kalahari/editor/clipboard_handler.h>

#include <QMimeData>
#include <QString>
#include <QTextCharFormat>
#include <QTextCursor>

namespace kalahari::editor::pasting {

/// @brief Clipboard text as the editor can store and save it
///
/// The line ends of every platform become paragraph breaks; U+2028 and a vertical tab (a
/// line break of Word) are a line break in the paragraph. Characters XML cannot hold
/// (control characters other than tab, unpaired surrogates, U+FFFE, U+FFFF) are dropped,
/// so pasted text cannot make the chapter file unreadable.
QString pastedPlainText(const QString& text);

/// @brief Insert MIME data at the cursor, replacing its selection, as one edit block
///
/// Kalahari content (KML) is parsed like a chapter file, so formatting, alignment and
/// annotations survive. Text from other programs comes as @p mode reads its HTML; in
/// PasteMode::Merge it takes the formatting of the insertion point with @p typed on top (a
/// format given for the text typed next), and then its own emphasis. Without HTML, or in
/// PasteMode::Text, the plain text takes the formatting of the insertion point and @p
/// typed, and its HTML tells its line breaks from its paragraph ends. Only the document
/// changes: the editor's cursor and view follow once the outermost edit block has ended.
/// The cursor ends after the inserted text.
void insertMimeData(QTextCursor& cursor, const QMimeData& source, PasteMode mode,
                    const QTextCharFormat& typed = QTextCharFormat());

}  // namespace kalahari::editor::pasting

#endif  // KALAHARI_EDITOR_DETAIL_PASTED_CONTENT_H
