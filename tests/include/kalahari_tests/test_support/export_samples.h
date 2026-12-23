// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file export_samples.h
/// @brief The sample book of the export tests and the helpers that read what they write

#ifndef KALAHARI_TESTS_TEST_SUPPORT_EXPORT_SAMPLES_H
#define KALAHARI_TESTS_TEST_SUPPORT_EXPORT_SAMPLES_H

#include <kalahari/editor/book_export.h>

#include <QByteArray>
#include <QHash>
#include <QLatin1StringView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <utility>
#include <vector>

namespace kalahari::test {

/// @brief The styles of a novel, as its pack has them
editor::ParagraphStyleSet novelStyles();

/// @brief A text with every kind of element the export knows (images/red.png, a missing image)
QString richKml();

/// @brief What the text of richKml() has, as the files of an export show it
namespace rich {

/// @brief The start of its paragraph of the formatted letters
inline constexpr QLatin1StringView FORMATTED("Plain");
/// @brief The start of its paragraph of the link
inline constexpr QLatin1StringView LINKED("A line");
/// @brief The start of its paragraph of the notes
inline constexpr QLatin1StringView NOTED("Note here");
/// @brief The start of its paragraph before its page break
inline constexpr QLatin1StringView BEFORE_PAGE_BREAK("After the table.");
/// @brief The start of its paragraph before its horizontal line
inline constexpr QLatin1StringView BEFORE_LINE("See figure");

/// @brief The heading of its section
inline constexpr QLatin1StringView SECTION_HEADING("Section");
/// @brief Its quote
inline constexpr QLatin1StringView QUOTE("A quote.");
/// @brief The caption of its first image
inline constexpr QLatin1StringView CAPTION("Figure 1. Red");

/// @brief The alternative text of its first image
inline constexpr QLatin1StringView IMAGE_TEXT("Red square");

/// @brief The colour behind its letters "marked" (KML bg), in the files of an export too
inline constexpr QLatin1StringView MARKED_BACKGROUND("#ffff00");

/// @brief The address of its link
inline constexpr QLatin1StringView ADDRESS("https://example.com/a?b=1&c=2");

/// @brief The text of its footnote
inline constexpr QLatin1StringView FOOTNOTE("The first note.");
/// @brief The text of its endnote
inline constexpr QLatin1StringView ENDNOTE("The end note.");
/// @brief The text of its comment (with Polish letters, so not in Latin-1)
inline constexpr QStringView COMMENT(u"Sprawdź datę.");
/// @brief The author of its comment
inline constexpr QLatin1StringView COMMENT_AUTHOR("Anna Nowak");

}  // namespace rich

/// @brief A book of a contents, a part and two chapters, its images in @p folder
editor::BookExport sampleBook(const QString& folder);

/// @brief A text of @p paragraphs paragraphs of a few lines
QString longKml(int paragraphs);

/// @brief A text item of a book, its title in the style of a chapter's title
editor::ExportItem textItem(const QString& id, const QString& title, const QString& kml);

/// @brief A book of @p items in the novel's styles
editor::BookExport bookOf(std::vector<editor::ExportItem> items);

/// @brief The files of a ZIP archive by name
QHash<QString, QByteArray> zipEntries(const QString& path);

/// @brief What writeZip() does with the archive that is there
enum class ZipWriting {
    Anew,  ///< The archive is made anew, with the files given only
    Into,  ///< The files given go into the archive, each in place of the file of its name
};

/// @brief Write the ZIP archive @p path with @p entries: the name of each file (UTF-8, "/"
///        between its folders) and its data
void writeZip(const QString& path, const QList<std::pair<QByteArray, QByteArray>>& entries,
              ZipWriting how = ZipWriting::Anew);

/// @brief The ids of the spine of the package of an e-book, in their order
QStringList spineOf(const QString& package);

/// @brief The pages of the e-book of @p entries (zipEntries()) in their reading order: the
///        files of the spine of its package, as its container names the package
QList<QByteArray> ebookPages(const QHash<QString, QByteArray>& entries);

/// @brief Whether the XML is well-formed
bool wellFormed(const QByteArray& xml);

/// @brief A red square of 40 pixels in images/red.png of @p folder
void writeRedSquare(const QString& folder);

/// @brief Copy a file to the folder of KALAHARI_EXPORT_SAMPLES, when the environment names one
void keepSample(const QString& path, const QString& name = QString());

/// @brief How many times @p part is in @p text
int count(const QString& text, const QString& part);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_TEST_SUPPORT_EXPORT_SAMPLES_H
