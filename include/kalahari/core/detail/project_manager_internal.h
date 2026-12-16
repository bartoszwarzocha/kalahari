// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_internal.h
/// @brief What the source files of ProjectManager share (not part of its API): the folders,
///        files and statuses of a book project, its time, and what libzip says of its archive

#ifndef KALAHARI_CORE_DETAIL_PROJECT_MANAGER_INTERNAL_H
#define KALAHARI_CORE_DETAIL_PROJECT_MANAGER_INTERNAL_H

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/text_statistics.h>

#include <QDateTime>
#include <QLatin1String>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <filesystem>

struct zip;        // zip_t of libzip
struct zip_error;  // zip_error_t of libzip

namespace kalahari::core::projects {

// ---------------------------------------------------------------------------------------------
// Defined in project_manager.cpp
// ---------------------------------------------------------------------------------------------

/// @brief Path @p path as Qt text
[[nodiscard]] QString toQString(const std::filesystem::path& path);

/// @brief Seconds since 1970 in UTC, as the .klh file keeps them
[[nodiscard]] QDateTime now();

// ---------------------------------------------------------------------------------------------
// Defined in project_manager_book_types.cpp
// ---------------------------------------------------------------------------------------------

/// @brief Statuses of text elements, from the first draft to the final text
[[nodiscard]] const QStringList& textStatuses();

// ---------------------------------------------------------------------------------------------
// Defined in project_manager_files.cpp
// ---------------------------------------------------------------------------------------------

/// @brief Folder of the files of @p place, relative to the project: the book's or the Workshop's
[[nodiscard]] QString folderOf(BookPlace place, const ProjectBook* book);

/// @brief @p path as the file system tells files apart: without the case of the letters on Windows
/// and macOS
[[nodiscard]] QString fileKey(const QString& path);

/// @brief Files of the elements of @p project in @p projectDir, as fileKey() of their absolute
/// paths; the elements whose ids @p skipped has are left out
[[nodiscard]] QSet<QString> fileKeysOf(const BookProject& project, const QString& projectDir,
                                       const QSet<QString>& skipped = {});

/// @brief Write @p data as the whole of file @p path, which is replaced only once it is written
[[nodiscard]] bool writeWhole(const QString& path, const QByteArray& data);

// ---------------------------------------------------------------------------------------------
// Defined in project_manager_texts.cpp
// ---------------------------------------------------------------------------------------------

/// @brief The scenes of text @p kml, whose words are @p words: a text without scene breaks is one
/// scene, whose words need not be counted again
[[nodiscard]] QList<KmlScene> scenesWith(const QString& kml, const WordTally& words);

/// @brief A chapter file that no element of @p project and no file of @p projectDir has, for a new
/// element of kind @p kindId in @p folder: <folder>/<kind>_001.kchapter, _002... A file whose
/// versions are still there (ChapterVersions: the file was deleted outside the program) is
/// not new: the new text would get them
[[nodiscard]] QString freeChapterFile(const BookProject& project, const QString& projectDir,
                                      const QString& folder, const QString& kindId);

/// @brief The text a new element of @p kind starts with: its template's, with the title and the
/// author of @p book in place of "{title}" and "{author}"; empty without a template
[[nodiscard]] QString startingText(const KindRef& kind, const ProjectBook& book);

// ---------------------------------------------------------------------------------------------
// Defined in project_manager_new_project.cpp
// ---------------------------------------------------------------------------------------------

/// @brief @p title as a file or folder name: characters that file systems do not allow become "_"
[[nodiscard]] QString safeFileName(const QString& title);

// ---------------------------------------------------------------------------------------------
// Defined in project_manager_cards.cpp
// ---------------------------------------------------------------------------------------------

/// @brief The colors of the cards of @p project, as many times as cards have them
[[nodiscard]] QStringList cardColorsOf(const BookProject& project);

// ---------------------------------------------------------------------------------------------
// Defined in project_manager_archive.cpp
// ---------------------------------------------------------------------------------------------

/// @brief Log of the database of a project, which has the changes not yet written to project.db
inline constexpr QLatin1String DATABASE_LOG("project.db-wal");

/// @brief Folder of the backups of the database, in a project's folder and in its archive
inline constexpr QLatin1String BACKUPS_FOLDER(".backups");

/// @brief Progress of writing or unpacking an archive, in percent, when it is done
inline constexpr int FULL_PROGRESS = 100;

/// @brief What libzip says went wrong
struct ZipFailure {
    QString text;         ///< Its description, in English
    int zipError = 0;     ///< Its error, ZIP_ER_*; 0 (ZIP_ER_OK) when it has none
    int systemError = 0;  ///< The error of the system (errno); 0 when it has none
};

/// @brief The failure that libzip's @p error describes
[[nodiscard]] ZipFailure failureOf(zip_error* error);

/// @brief Archive @p path opened with libzip's @p flags; nullptr, with what went wrong in @p
/// failure, when it cannot be opened
[[nodiscard]] zip* openZip(const QString& path, int flags, ZipFailure* failure);

}  // namespace kalahari::core::projects

#endif  // KALAHARI_CORE_DETAIL_PROJECT_MANAGER_INTERNAL_H
