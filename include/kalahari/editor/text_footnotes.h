// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_footnotes.h
/// @brief Footnotes and endnotes: a number in the text with the text of its note inside it
///
/// A note is a character of its paragraph (the object replacement character, U+FFFC) with a
/// format of the object type FOOTNOTE_OBJECT that keeps the note's id, its kind and its text.
/// The editor shows the character as the note's number, raised; the number is not kept: the
/// notes of each kind are counted in the order of the text (FootnoteNumbers). The note's own
/// text is shown apart from the text: a footnote at the bottom of its page (under its
/// paragraph in the continuous views), an endnote after the last paragraph.
///
/// The note travels with its character: the document's undo, the clipboard and drag and drop
/// take it with the text around it, and deleting the number deletes the note. Its text is
/// KML of the inside of a paragraph (formatting, links, line breaks); a note of several
/// paragraphs has them as <p> elements. It has no images, annotations or notes of its own.
///
/// KML writes a note as <footnote id="f3a9c1">Its text</footnote> or
/// <endnote id="f3a9c1">Its text</endnote> at the place of its number (docs/kml_format.md).
/// The old <footnote> on a range of the text (with a "number" attribute) is read as the text it
/// held, without a mark.

#ifndef KALAHARI_EDITOR_TEXT_FOOTNOTES_H
#define KALAHARI_EDITOR_TEXT_FOOTNOTES_H

#include <kalahari/editor/format_run.h>

#include <QSet>
#include <QString>
#include <QTextFormat>

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

class QTextBlock;
class QTextCharFormat;
class QTextDocument;
class QXmlStreamAttributes;
class QXmlStreamReader;

namespace kalahari::editor {

/// @brief The object type of a note's number
inline constexpr int FOOTNOTE_OBJECT = QTextFormat::UserObject + 8;

/// @brief The note's id, unique in its text (QString)
inline constexpr int FOOTNOTE_ID_PROPERTY = QTextFormat::UserProperty + 210;

/// @brief Whether the note is an endnote (bool); without it a footnote
inline constexpr int FOOTNOTE_ENDNOTE_PROPERTY = QTextFormat::UserProperty + 211;

/// @brief The note's text: KML of the inside of a paragraph, or of its <p> elements (QString)
inline constexpr int FOOTNOTE_CONTENT_PROPERTY = QTextFormat::UserProperty + 212;

/// @brief The paragraph style the text of the notes is shown in
inline constexpr const char* FOOTNOTE_STYLE_ID = "footnote";

/// @brief What a note is
enum class NoteKind {
    Footnote,  ///< At the bottom of its page
    Endnote,   ///< After the last paragraph of its text
};

/// @brief A note: its id, its kind and its text
struct Footnote {
    QString id;                          ///< Unique in its text
    NoteKind kind = NoteKind::Footnote;  ///< A footnote or an endnote
    QString content;                     ///< KML of its paragraphs (see the file's comment)

    bool operator==(const Footnote&) const = default;
};

/// @brief How the numbers of the notes of a kind look
enum class NoteNumberFormat {
    Decimal,     ///< 1, 2, 3
    LowerAlpha,  ///< a, b, c ... z, aa, bb
    UpperAlpha,  ///< A, B, C
    LowerRoman,  ///< i, ii, iii
    UpperRoman,  ///< I, II, III
    Symbols,     ///< *, †, ‡, §, then the same twice: **, ††
};

/// @brief An endnote of another text of the book, shown after this one (the endnotes at the
///        end of the book)
struct BookEndnote {
    QString elementId;  ///< Its text
    QString id;         ///< Its id there
    QString number;     ///< As it is numbered there
    QString content;    ///< Its text: KML

    bool operator==(const BookEndnote&) const = default;
};

/// @brief What the numbers and the endnotes of a text depend on outside it
struct FootnoteContext {
    /// @brief How the footnotes are numbered
    NoteNumberFormat footnoteFormat = NoteNumberFormat::Decimal;
    /// @brief How the endnotes are numbered
    NoteNumberFormat endnoteFormat = NoteNumberFormat::LowerRoman;
    int footnotesBefore = 0;  ///< The numbers the text goes on from (the notes before it in
    int endnotesBefore = 0;   ///< its chapter, or in the book when it numbers them through)
    /// Its own endnotes after its last paragraph; false: at the end of the book, after
    /// another text
    bool endnotesHere = true;
    /// The endnotes of the book's other texts in reading order, shown with its own after its
    /// last paragraph (the last chapter of a book whose endnotes are at its end)
    std::vector<BookEndnote> otherEndnotes;
    /// How many of otherEndnotes come before its own (the texts before it); the rest after
    size_t otherEndnotesBefore = 0;

    bool operator==(const FootnoteContext&) const = default;
};

/// @brief The format of a number of a book's numbering of notes ("1", "a", "A", "i", "I",
///        "*"); Decimal for one it does not know
NoteNumberFormat noteNumberFormatOf(const QString& code);

/// @brief The text of a number in a format: "3", "c", "C", "iii", "III", "‡"
QString noteNumberText(int number, NoteNumberFormat format);

// =============================================================================
// The notes in the formats
// =============================================================================

/// @brief The note a format is the number of (std::nullopt: none)
std::optional<Footnote> footnoteOf(const QTextFormat& format);

/// @brief Make a format the number of a note
void setFootnote(QTextCharFormat& format, const Footnote& note);

/// @brief Whether a format is the number of a note
bool isFootnoteFormat(const QTextFormat& format);

/// @brief A format without a note in it (the format of text typed next to a number)
void clearFootnote(QTextCharFormat& format);

/// @brief Whether a paragraph holds the number of a note
bool hasNotes(const QTextBlock& block);

/// @brief A new id of an element of the text (a note, a number of a caption), none of
///        @p taken: @p letter and six hexadecimal digits
QString newTextId(QChar letter, const QSet<QString>& taken);

/// @brief A new id of a note, none of @p taken: "f" and six hexadecimal digits
QString newFootnoteId(const QSet<QString>& taken);

// =============================================================================
// The notes of a text
// =============================================================================

/// @brief A note at its place
struct NotePlace {
    int position = 0;  ///< Its number's character in the document
    Footnote note;     ///< Its id, its kind and its text

    bool operator==(const NotePlace&) const = default;
};

/// @brief The notes of a document, in text order
std::vector<NotePlace> notesIn(const QTextDocument& document);

/// @brief The notes of a paragraph, in text order
std::vector<NotePlace> notesIn(const QTextBlock& block);

/// @brief The note with an id (std::nullopt: none)
std::optional<NotePlace> findNote(const QTextDocument& document, const QString& id);

/// @brief The note whose number is at a position of a document (std::nullopt: none)
std::optional<Footnote> noteAtPosition(const QTextDocument& document, int position);

/// @brief Give the note whose number is at a position of a document a new text: a change of
///        the number's format, an edit of the document (in the undo step open, if any)
/// @return false without a note there
bool setNoteContentAt(QTextDocument& document, int position, const QString& content);

/// @brief The ids of the notes of a document
QSet<QString> noteIds(const QTextDocument& document);

/// @brief The numbers of the notes of a text
class FootnoteNumbers {
public:
    FootnoteNumbers() = default;

    /// @brief Count the notes of a document
    FootnoteNumbers(const QTextDocument& document, const FootnoteContext& context);

    /// @brief The notes, in text order
    [[nodiscard]] const std::vector<NotePlace>& notes() const { return m_notes; }

    /// @brief The number the note at a position shows (empty: no note there)
    [[nodiscard]] QString numberAt(int position) const;

    /// @brief The number of the note @p index of notes()
    [[nodiscard]] const QString& number(size_t index) const { return m_numbers.at(index); }

    /// @brief The number of the note with an id (empty: none)
    [[nodiscard]] QString numberOf(const QString& id) const;

    /// @brief The note at a position (nullptr: none)
    [[nodiscard]] const NotePlace* noteAt(int position) const;

    /// @brief The document's characters from @p from on moved by @p delta (a change of the
    ///        text without a note: the numbers stay, their places move)
    void shift(int from, int delta);

private:
    std::vector<NotePlace> m_notes;
    std::vector<QString> m_numbers;  ///< Of each note
    FootnoteContext m_context;
};

// =============================================================================
// The text of a note
// =============================================================================

/// @brief A paragraph of a note's text
struct NoteParagraph {
    QString text;                    ///< Its characters (a line break: QChar::LineSeparator)
    std::vector<FormatRun> formats;  ///< Its formatting, in text order

    /// @brief The same characters and the same formatting
    bool operator==(const NoteParagraph& other) const;
};

/// @brief The paragraphs of a note's text (at least one)
std::vector<NoteParagraph> noteParagraphs(const QString& content);

/// @brief A note's text as KML paragraphs: its <p> elements, or its inline text in one
QString noteParagraphsKml(const QString& content);

/// @brief A note's text as plain text: its paragraphs one a line, a line break a space
QString notePlainText(const QString& content);

/// @brief Whether a note's text has no character but spaces
bool isEmptyNoteContent(const QString& content);

/// @brief A note's text as it is searched and checked: its paragraphs one a line ('\n'), a
///        line break QChar::LineSeparator; a position in it is one of the note's document
///        (setNoteContent()), and of the note's text as the editor shows it
QString noteText(const QString& content);

/// @brief A range of the text of a note (positions of noteText())
struct NoteRange {
    QString id;      ///< The note's
    int start = 0;   ///< Its first position
    int length = 0;  ///< How many positions

    bool operator==(const NoteRange&) const = default;
};

/// @brief A note's text with ranges of its noteText() replaced by @p text, each in the
///        formatting of its first character
/// @param ranges Their starts and lengths, in text order, none in another
QString replacedNoteContent(const QString& content,
                            const std::vector<std::pair<int, int>>& ranges, const QString& text);

/// @brief A document of a note's text (the frame it is written in): its paragraphs with their
///        formatting; the document's own font stays
void setNoteContent(QTextDocument& document, const QString& content);

/// @brief The note's text of a document (the frame): KML of its paragraph, or of its <p>
///        elements; only the formatting a note keeps (bold, italic, underline, strikethrough,
///        raised and lowered text, links)
QString noteContentOf(const QTextDocument& document);

/// @brief The formatting a note keeps of a format: bold, italic, underline, strikethrough,
///        raised and lowered text and a link
QTextCharFormat noteFormatOf(const QTextCharFormat& format);

// =============================================================================
// KML
// =============================================================================

/// @brief The element of a note: <footnote id="...">its text</footnote> or <endnote ...>
QString noteKml(const Footnote& note);

/// @brief Whether a <footnote> is the old one on a range of the text (it has a number): its
///        text stays in the paragraph, without a mark
bool isOldFootnote(const QXmlStreamAttributes& attributes);

/// @brief The note of the element the reader is at (<footnote> or <endnote>): its id (empty
///        without one), its kind and its text, the inside of the element as it is written; the
///        reader is left at the element's end
Footnote readNoteElement(QXmlStreamReader& reader);

/// @brief The notes of a text's KML, in text order, as the editor reads them (a note without
///        an id, or with the id of one before it, gets an id of its own)
std::vector<Footnote> notesOfKml(const QString& kml);

/// @brief A note with the words of its paragraph just before its number (the Footnotes panel)
struct NoteInText {
    Footnote note;   ///< The note
    QString before;  ///< At most the words asked for, "…" first when the paragraph has more

    bool operator==(const NoteInText&) const = default;
};

/// @brief The notes of a text's KML as notesOfKml() reads them, each with at most @p words
///        words of its paragraph before its number (the text of the other notes and of the
///        fields left out)
std::vector<NoteInText> notesInKml(const QString& kml, int words);

/// @brief At most the last @p words words of @p text, "…" first when it has more; the
///        objects of the text (U+FFFC: notes, images, fields) left out
QString lastWords(const QString& text, int words);

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_TEXT_FOOTNOTES_H
