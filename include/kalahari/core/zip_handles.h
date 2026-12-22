// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file zip_handles.h
/// @brief Archives of libzip opened for reading, and files read from them, that close
///        themselves

#ifndef KALAHARI_CORE_ZIP_HANDLES_H
#define KALAHARI_CORE_ZIP_HANDLES_H

#include <zip.h>

#include <cstddef>
#include <memory>

namespace kalahari::core {

/// @brief Closes an archive of libzip without writing it, or a file read from it
struct ZipCloser {
    /// @brief Closes @p archive without writing it
    void operator()(zip_t* archive) const { zip_discard(archive); }
    /// @brief Closes @p file
    void operator()(zip_file_t* file) const { zip_fclose(file); }
};

/// @brief An archive of libzip opened for reading, e.g. with openZipFile()
using ZipArchive = std::unique_ptr<zip_t, ZipCloser>;

/// @brief A file of an archive of libzip opened for reading, e.g. with zip_fopen_index()
using ZipFile = std::unique_ptr<zip_file_t, ZipCloser>;

/// @brief Bytes of a file of an archive that libzip reads at a time
inline constexpr std::size_t ZIP_READ_CHUNK = 8192;

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_ZIP_HANDLES_H
