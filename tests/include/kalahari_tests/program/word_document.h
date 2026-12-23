// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file word_document.h
/// @brief A Word document as Word reads it, for the tests of the whole program: its
///        paragraphs, their styles and the formatting of their letters, the headings Word
///        shows in its navigation pane, its notes, its comments and its properties

#ifndef KALAHARI_TESTS_PROGRAM_WORD_DOCUMENT_H
#define KALAHARI_TESTS_PROGRAM_WORD_DOCUMENT_H

#include <QHash>
#include <QList>
#include <QString>

class QXmlStreamReader;

namespace kalahari::test {

/// @brief A run of a paragraph of a Word document: letters of one formatting
struct WordRun {
    QString text;  ///< Its letters
    /// Its formatting as Word reads it: the elements of its properties (w:rPr) by name, each
    /// with its value (w:val; of w:rFonts the font of its Latin letters, w:ascii; of w:shd the
    /// colour behind its letters, w:fill), empty for a switch without one ("b": bold); and
    /// the reference to a note in it (w:footnoteReference, w:endnoteReference) with the id
    /// of the note
    QHash<QString, QString> marks;
    QString link;  ///< The address its link goes to (w:hyperlink); empty: none
};

/// @brief A paragraph of a Word document
struct WordParagraph {
    QString style;         ///< The id of its style (w:pStyle); empty: the default one
    QString text;          ///< Its text; a page break before it or in it is "\f"
    bool line = false;     ///< A line along it (w:pBdr), as Word draws a horizontal line
    QList<WordRun> runs;   ///< Its runs, in their order
};

/// @brief A comment of a Word document, as Word shows it beside the text
struct WordComment {
    QString author;  ///< Who wrote it (w:author)
    QString text;    ///< Its text, its paragraphs one after another
};

/// @brief The body of a Word document (word/document.xml) and its styles (word/styles.xml),
///        read as Word reads them, independently of the program's own reader
class WordDocument {
public:
    /// @brief The document of the file @p path; without its parts, no paragraphs
    explicit WordDocument(const QString& path);

    /// @brief Its paragraphs, in their order, those of the tables too
    [[nodiscard]] const QList<WordParagraph>& paragraphs() const { return m_paragraphs; }

    /// @brief The index of the first paragraph whose text, without its page breaks, is
    ///        @p text or starts with it; -1 without one
    [[nodiscard]] qsizetype find(const QString& text) const;

    /// @brief The text of the document as it reads: its paragraphs one after another, each
    ///        ended by "\n", a page break "\f"
    [[nodiscard]] QString text() const;

    /// @brief The level of style @p id in the navigation pane of Word, 1 for the top: the
    ///        outline level of the style (w:outlineLvl) or the one Word's own "heading N"
    ///        has, of the style or of one it is based on; 0 for a style of the text
    [[nodiscard]] int headingLevel(const QString& id) const;

    /// @brief The name of style @p id (w:name); empty for a style the document does not have
    [[nodiscard]] QString styleName(const QString& id) const;

    /// @brief The run of the paragraph that starts with @p paragraph whose letters are
    ///        @p text, the first after the letters @p after when they are given; nullptr
    ///        without one
    [[nodiscard]] const WordRun* run(const QString& paragraph, const QString& text,
                                     const QString& after = QString()) const;

    /// @brief The paragraphs of its footnotes and its endnotes (word/footnotes.xml,
    ///        word/endnotes.xml), in their order
    [[nodiscard]] const QList<WordParagraph>& notes() const { return m_notes; }

    /// @brief Its comments (word/comments.xml), in their order
    [[nodiscard]] const QList<WordComment>& comments() const { return m_comments; }

    /// @brief The property @p name of the document (docProps/core.xml: "title", "creator"),
    ///        as Word shows it in the properties of the file; empty without it
    [[nodiscard]] QString property(const QString& name) const { return m_properties.value(name); }

    /// @brief The language of its text, in which Word checks the spelling: that of its
    ///        default formatting (w:docDefaults, w:lang); empty without one
    [[nodiscard]] const QString& language() const { return m_language; }

private:
    /// A style of the document
    struct Style {
        QString name;           ///< Its name
        QString basedOn;        ///< The id of the style it is based on; empty: none
        int outlineLevel = -1;  ///< Its outline level, 0 for the top; -1: none of its own
    };

    void readStyles(const QByteArray& xml);
    /// The element @p reader is at, inside a style: what it says of @p style
    static void readStyleElement(const QXmlStreamReader& reader, Style& style);
    /// Its comments of @p xml (word/comments.xml)
    void readComments(const QByteArray& xml);
    /// Its properties of @p xml (docProps/core.xml)
    void readProperties(const QByteArray& xml);

    QList<WordParagraph> m_paragraphs;
    QHash<QString, Style> m_styles;
    QList<WordParagraph> m_notes;
    QList<WordComment> m_comments;
    QHash<QString, QString> m_properties;
    QString m_language;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WORD_DOCUMENT_H
