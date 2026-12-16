// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file unicode_paths.cpp
/// @brief Paths with any characters: as UTF-8 text, from UTF-8 text, and the ZIP archives in
/// them

#include <kalahari/core/unicode_paths.h>

#include <zip.h>

#include <filesystem>
#include <string>
#include <string_view>

namespace kalahari::core {

std::string pathText(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

std::filesystem::path pathOfText(std::string_view text) {
    return {std::u8string(text.begin(), text.end())};
}

zip_source* zipFileSource(const std::filesystem::path& path, zip_error* error) {
#ifdef _WIN32
    // Narrow file names are not Unicode on Windows
    return zip_source_win32w_create(path.c_str(), 0, -1, error);
#else
    return zip_source_file_create(path.c_str(), 0, -1, error);
#endif
}

zip* openZipFile(const std::filesystem::path& path, int flags, int* error) {
    zip_error_t zipError;
    zip_error_init(&zipError);
    zip_t* archive = openZipFile(path, flags, &zipError);
    if (archive == nullptr && error != nullptr) {
        *error = zip_error_code_zip(&zipError);
    }
    zip_error_fini(&zipError);
    return archive;
}

zip* openZipFile(const std::filesystem::path& path, int flags, zip_error* error) {
    zip_source_t* source = zipFileSource(path, error);
    zip_t* archive = source != nullptr ? zip_open_from_source(source, flags, error) : nullptr;
    if (archive == nullptr && source != nullptr) {
        zip_source_free(source);
    }
    return archive;
}

}  // namespace kalahari::core
