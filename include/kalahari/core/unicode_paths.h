// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file unicode_paths.h
/// @brief Paths with any characters: as UTF-8 text, from UTF-8 text, and the ZIP archives in
/// them
///
/// On Windows, std::filesystem::path::string() converts a path to the code page of the system
/// and throws when the code page has no place for a character of the path ("ś" in a code page
/// of Western Europe, "Ж" in a Polish one), and a path made from narrow text takes the text in
/// that code page. A folder of the user, of a book or of the program can have any name, so the
/// program takes the text of a path in UTF-8, the encoding of its log, of Qt and of libzip's
/// names of entries.

#ifndef KALAHARI_CORE_UNICODE_PATHS_H
#define KALAHARI_CORE_UNICODE_PATHS_H

#include <filesystem>
#include <string>
#include <string_view>

struct zip;         // zip_t of libzip
struct zip_error;   // zip_error_t of libzip
struct zip_source;  // zip_source_t of libzip

namespace kalahari::core {

/// @brief Path @p path as UTF-8 text, for the log, the messages and Python
std::string pathText(const std::filesystem::path& path);

/// @brief The path of UTF-8 text @p text, e.g. of the name of an entry of a ZIP archive
std::filesystem::path pathOfText(std::string_view text);

/// @brief A source of libzip for the file @p path, as zip_source_file_create() makes it
///
/// zip_source_file_create() takes a narrow file name, which on Windows is not Unicode; this
/// takes the path itself. libzip reads the file when it opens an archive of the source, or when
/// it closes an archive the source was added to.
/// @param error Gets what went wrong when the source cannot be made
/// @return The source, freed with zip_source_free() unless libzip took it; nullptr when it
///         cannot be made
zip_source* zipFileSource(const std::filesystem::path& path, zip_error* error);

/// @brief Open the ZIP archive @p path with libzip, as zip_open() does
///
/// zip_open() takes a narrow file name, which on Windows is not Unicode; this takes the path
/// itself, so an archive in a folder of any name opens.
/// @param flags Flags of zip_open(): ZIP_RDONLY, ZIP_CREATE...
/// @param error Gets the error of libzip (ZIP_ER_*) when the archive does not open; may be null
/// @return The archive, closed with zip_close() or zip_discard(); nullptr when it does not open
zip* openZipFile(const std::filesystem::path& path, int flags, int* error);

/// @brief Open the ZIP archive @p path with libzip, as openZipFile() above does, with all that
///        libzip says when it does not open: its error, the error of the system and the text
/// @param error Initialized by the caller (zip_error_init()), which also frees it
///              (zip_error_fini())
zip* openZipFile(const std::filesystem::path& path, int flags, zip_error* error);

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_UNICODE_PATHS_H
