// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file ebook_file.h
/// @brief An e-book (EPUB) as a reader of e-books reads it, for the tests of the whole
///        program: the data of its package, its files, its pages in their order with the
///        elements of their text, its styles and its contents
///
/// The e-book is read as the EPUB standard says a reader reads it, independently of the
/// program's own writer: the container names the package, the package its files and the
/// order of its pages (the spine), the navigation document its contents.

#ifndef KALAHARI_TESTS_PROGRAM_EBOOK_FILE_H
#define KALAHARI_TESTS_PROGRAM_EBOOK_FILE_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

namespace kalahari::test {

/// @brief A file of an e-book that its package names (an item of its manifest)
struct EbookItem {
    QString id;          ///< Its id
    QString path;        ///< Its path in the e-book
    QString mediaType;   ///< What it is ("image/png")
    QString properties;  ///< What it is for ("cover-image", "nav"); empty: nothing more
};

/// @brief An element of a page of an e-book, as its XHTML has it
struct EbookElement {
    QString name;                        ///< Its name, without its namespace ("span")
    QHash<QString, QString> attributes;  ///< Its attributes by their names ("epub:type")
};

/// @brief Letters of a page of an e-book, in the elements around them
struct EbookRun {
    QString text;                  ///< Its letters
    QList<EbookElement> elements;  ///< The elements around it, from the outermost
};

/// @brief An entry of the contents of an e-book
struct EbookEntry {
    QString title;  ///< Its title
    int level = 0;  ///< How deep it is: 0 at the top, 1 under an entry of the top
};

/// @brief An e-book as a reader of e-books reads it
class EbookFile {
public:
    /// @brief The e-book of the file @p path, which a reader opens
    explicit EbookFile(const QString& path);

    /// @brief The texts of the element of its data @p name ("title", "creator", "language",
    ///        "identifier", "publisher" of Dublin Core), in their order
    [[nodiscard]] QStringList data(const QString& name) const { return m_data.value(name); }

    /// @brief The files its package names, in their order
    [[nodiscard]] const QList<EbookItem>& items() const { return m_items; }

    /// @brief The file of the e-book at @p path; empty without one
    [[nodiscard]] QByteArray file(const QString& path) const { return m_files.value(path); }

    /// @brief The paths of its pages, in the order of reading (its spine)
    [[nodiscard]] const QStringList& pages() const { return m_pages; }

    /// @brief The index of the first page whose text has @p text; -1 without one
    [[nodiscard]] qsizetype pageWith(const QString& text) const;

    /// @brief The letters of page @p page (an index of pages()), each run in the elements
    ///        around it, in their order
    [[nodiscard]] QList<EbookRun> runs(qsizetype page) const;

    /// @brief The run of page @p page whose letters are @p text, the first right after the
    ///        letters @p after when they are given; an empty run without one
    [[nodiscard]] EbookRun run(qsizetype page, const QString& text,
                               const QString& after = QString()) const;

    /// @brief The elements @p name of page @p page ("img"), in their order
    [[nodiscard]] QList<EbookElement> elements(qsizetype page, QStringView name) const;

    /// @brief Its styles: the text of each of its style sheets (text/css), one after another
    [[nodiscard]] QString styles() const;

    /// @brief The contents a reader of EPUB 3 shows: the table of contents of its navigation
    ///        document (nav epub:type="toc"), in its order
    [[nodiscard]] QList<EbookEntry> contents() const;

    /// @brief The contents older readers show: those of its NCX file (toc.ncx), in their
    ///        order
    [[nodiscard]] QList<EbookEntry> olderContents() const;

private:
    /// The data, the files and the spine of the package at @p path
    void readPackage(const QString& path);
    /// The file of the package with the properties @p properties ("nav"); empty: none
    [[nodiscard]] QByteArray fileFor(QStringView properties) const;

    QHash<QString, QByteArray> m_files;
    QHash<QString, QStringList> m_data;
    QList<EbookItem> m_items;
    QStringList m_pages;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_EBOOK_FILE_H
