// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file sample_book.h
/// @brief The sample book of the tests of the whole program: a novel with every kind of
///        content the program has, always the same

#ifndef KALAHARI_TESTS_PROGRAM_SAMPLE_BOOK_H
#define KALAHARI_TESTS_PROGRAM_SAMPLE_BOOK_H

#include <QLatin1StringView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <array>

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari::test {

/// @brief A novel in a folder of its own, in the language of the program, open in a book
///        (core::ProjectManager) until the sample book goes: a dedication; a part of two
///        chapters, the first with every kind of element of a text (export_samples.h,
///        richKml()), the second with an own field of the book (the narrator's name); a chapter
///        after the part; an afterword; a chapter taken out of the book, its file left in the
///        book's folder; and in the Workshop a character, a location and an item with their
///        cards (the characters with an own field of a list of values, their role), a note, a
///        clipping, a mind map, a timeline, a picture, a book read for the novel (a source with
///        its bibliographic description, an ISBN) and words quoted from it, and a PDF document
class SampleBook {
public:
    /// @brief A text of the book: its element and its title
    struct Text {
        QString id;     ///< The id of its element
        QString title;  ///< Its title
    };

    /// @brief Make the book in @p book, which has no book open, save it and open it again
    explicit SampleBook(core::ProjectManager& book);
    /// @brief Closes the book without asking
    ~SampleBook();
    SampleBook(const SampleBook&) = delete;
    SampleBook& operator=(const SampleBook&) = delete;
    SampleBook(SampleBook&&) = delete;
    SampleBook& operator=(SampleBook&&) = delete;

    /// @brief The book's file (.klh)
    [[nodiscard]] const QString& file() const { return m_file; }

    /// @brief The texts of the book, in its order: the dedication, the chapters, the afterword
    [[nodiscard]] const QList<Text>& texts() const { return m_texts; }

    /// @brief The id of the chapter with every kind of element of a text
    [[nodiscard]] const QString& richChapter() const { return m_richChapter; }

    /// @brief The title of that chapter
    [[nodiscard]] static QString richChapterTitle();

    /// @brief The title of the chapter after the part, of three plain paragraphs
    ///        (PLAIN_PARAGRAPHS)
    [[nodiscard]] static QString plainChapterTitle();

    /// @brief The paragraphs of the chapter after the part; the afterword has the last two
    ///        too
    static constexpr std::array<QLatin1StringView, 3> PLAIN_PARAGRAPHS = {
        QLatin1StringView("Morning came grey."),
        QLatin1StringView("The road went on to the salt flats, white and still under the moon."),
        QLatin1StringView("Nobody spoke.")};

    /// @brief The title of the part of the book, of the chapter with every kind of element and
    ///        of the chapter of dialogues
    static constexpr QLatin1StringView PART_TITLE{"Part One: The Coast"};

    /// @brief The title of the dedication, before the parts
    static constexpr QLatin1StringView DEDICATION_TITLE{"Dedication"};
    /// @brief The title of the afterword, after the parts
    static constexpr QLatin1StringView AFTERWORD_TITLE{"Afterword"};

    /// @brief The paragraph of the dedication
    static constexpr QLatin1StringView DEDICATION{"For my sister."};
    /// @brief The first paragraph of the afterword
    static constexpr QLatin1StringView AFTERWORD{"This story began on a journey."};

    /// @brief The first paragraph of the second scene of the other chapter of the part,
    ///        after its scene break
    static constexpr QLatin1StringView SECOND_SCENE{"Night came quickly."};

    /// @brief The title of the PDF document of the Workshop
    static constexpr QLatin1StringView DOCUMENT_TITLE{"Notes on the Salt Trade"};

    /// @brief The title of the card of the character of the Workshop, which has the own field
    ///        Role, a list of values
    static constexpr QLatin1StringView CHARACTER{"Leila"};

    /// @brief The title of the card of the place of the Workshop
    static constexpr QLatin1StringView PLACE{"The Old Well"};

    /// @brief What the writer wrote in the book: its names (the titles of its elements, its
    ///        title and its author) and its texts as they read, without their marks; the
    ///        program shows them as written, in every language
    [[nodiscard]] const QStringList& written() const { return m_written; }

private:
    /// In the Workshop a book read for the novel, a source with its description, and words
    /// quoted from it
    void addSource();

    /// The own field of the book, the narrator's name: the paragraph of a text with it
    [[nodiscard]] QString addNarrator();

    /// The own field of the cards of the characters with a list of values, their role, and
    /// its first value on the card of @p character
    void addRole(const QString& character);

    /// In the Workshop a PDF document of one page
    void addDocument();

    /// Note @p kml, a text of the writer, as it reads
    void noteText(const QString& kml);

    QTemporaryDir m_folder;
    core::ProjectManager& m_book;
    QString m_file;
    QList<Text> m_texts;
    QString m_richChapter;
    QStringList m_written;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_SAMPLE_BOOK_H
