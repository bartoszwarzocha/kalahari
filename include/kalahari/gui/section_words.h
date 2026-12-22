// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file section_words.h
/// @brief How the program's sentences name the front, main and back part of a book

#ifndef KALAHARI_GUI_SECTION_WORDS_H
#define KALAHARI_GUI_SECTION_WORDS_H

#include "kalahari/core/book_type_package.h"

#include <QCoreApplication>
#include <QString>

namespace kalahari {
namespace core {
struct ProjectBook;
} // namespace core

namespace gui {

/// @brief A part of the book (front, main or back) as the program's sentences name it
///
/// The words are in the language of the program and follow the book's set of names, while the
/// Navigator shows the names themselves in the language of the book: "at the end of the main
/// section" in English, "na końcu sekcji głównej" or "na końcu tekstu głównego" in Polish.
/// The writer's own names are quoted after the word for a section: "in the section "Story"".
/// The parts of a book without sections are named after their place in the book: "at the
/// beginning of the book", "in the content of the book", "at the end of the book".
///
/// Each phrase is whole, with its preposition, so that a language can say it its own way;
/// capitalized() starts a sentence or an option with it.
struct SectionWords {
    Q_DECLARE_TR_FUNCTIONS(SectionWords)

public:
    QString inPart;   ///< As in "the last one %1": "in the main section"
    QString atStart;  ///< As in "The prologue goes %1": "at the start of the main section"
    QString atEnd;    ///< As in "The part is added %1": "at the end of the main section"

    /// @brief The words for @p place (Front, Main or Back) of @p book
    /// @param book The book; nullptr: a book with the first set of names
    static SectionWords forPart(const core::ProjectBook* book, core::BookPlace place);

    /// @brief @p phrase with a capital letter, at the start of a sentence or of an option:
    /// "At the end of the main section"
    static QString capitalized(const QString& phrase);

    /// @brief The name of @p place (Front, Main or Back) of a book without sections, for the
    /// group of its kinds: "Beginning of the Book", "Content", "End of the Book"
    static QString groupName(core::BookPlace place);

private:
    /// @brief The words for @p place (Front, Main or Back) of a book with the set of names
    /// @p set; those of the first set for a set this version does not know
    static SectionWords forSet(const QString& set, core::BookPlace place);
};

} // namespace gui
} // namespace kalahari

#endif  // KALAHARI_GUI_SECTION_WORDS_H
