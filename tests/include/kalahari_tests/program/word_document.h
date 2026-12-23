// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file word_document.h
/// @brief A Word document as Word reads it, for the tests of the whole program: its
///        paragraphs, their styles, and the headings Word shows in its navigation pane

#ifndef KALAHARI_TESTS_PROGRAM_WORD_DOCUMENT_H
#define KALAHARI_TESTS_PROGRAM_WORD_DOCUMENT_H

#include <QHash>
#include <QList>
#include <QString>

class QXmlStreamReader;

namespace kalahari::test {

/// @brief A paragraph of a Word document
struct WordParagraph {
    QString style;      ///< The id of its style (w:pStyle); empty: the default one
    QString text;       ///< Its text; a page break before it or in it is "\f"
    bool line = false;  ///< A line along it (w:pBdr), as Word draws a horizontal line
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

private:
    /// A style of the document
    struct Style {
        QString name;           ///< Its name
        QString basedOn;        ///< The id of the style it is based on; empty: none
        int outlineLevel = -1;  ///< Its outline level, 0 for the top; -1: none of its own
    };

    void readBody(const QByteArray& xml);
    void readStyles(const QByteArray& xml);
    /// The element @p reader is at, inside a style: what it says of @p style
    static void readStyleElement(const QXmlStreamReader& reader, Style& style);

    QList<WordParagraph> m_paragraphs;
    QHash<QString, Style> m_styles;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WORD_DOCUMENT_H
