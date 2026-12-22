// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file sample_book.h
/// @brief The sample book of the tests of the whole program: a novel with every kind of
///        content the program has, always the same

#ifndef KALAHARI_TESTS_PROGRAM_SAMPLE_BOOK_H
#define KALAHARI_TESTS_PROGRAM_SAMPLE_BOOK_H

#include <QString>
#include <QStringList>
#include <QTemporaryDir>

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari::test {

/// @brief A novel in a folder of its own, open in a book (core::ProjectManager) until the
///        sample book goes: a dedication; a part of two chapters, the first with every kind of
///        element of a text (export_samples.h, richKml()); a chapter after the part; an
///        afterword; a chapter taken out of the book, its file left in the book's folder; and
///        in the Workshop a character, a location and an item with their cards, a note, a
///        clipping, a mind map, a timeline and a picture
class SampleBook {
public:
    /// @brief Make the book in @p book, which has no book open, save it and open it again
    explicit SampleBook(core::ProjectManager& book);
    /// @brief Closes the book without asking
    ~SampleBook();
    SampleBook(const SampleBook&) = delete;
    SampleBook& operator=(const SampleBook&) = delete;
    SampleBook(SampleBook&&) = delete;
    SampleBook& operator=(SampleBook&&) = delete;

    /// @brief The id of the chapter with every kind of element of a text
    [[nodiscard]] const QString& richChapter() const { return m_richChapter; }

    /// @brief The title of that chapter
    [[nodiscard]] static QString richChapterTitle();

    /// @brief The names of the book itself (the titles of its elements, its title and its
    ///        author): words the program shows as the writer wrote them, in every language
    [[nodiscard]] const QStringList& names() const { return m_names; }

private:
    QTemporaryDir m_folder;
    core::ProjectManager& m_book;
    QString m_richChapter;
    QStringList m_names;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_SAMPLE_BOOK_H
