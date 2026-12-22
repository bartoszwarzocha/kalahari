// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file markdown_images.h
/// @brief Export to Markdown: the images of the file, the files of the book referenced from
///        its folder or copied to a folder of images beside it (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_MARKDOWN_IMAGES_H
#define KALAHARI_EDITOR_DETAIL_MARKDOWN_IMAGES_H

#include <kalahari/editor/book_export.h>
#include <kalahari/editor/image_store.h>

#include <QHash>
#include <QSet>
#include <QString>

namespace kalahari::editor {

struct ImageProperties;

namespace markdown {

/// @brief The images of a Markdown file: each one's reference, its file written once
class MarkdownImages {
public:
    /// @param folder The folder of the Markdown file
    /// @param folderName The name of the folder of the images copied, beside the file
    MarkdownImages(const BookExport& book, QString folder, QString folderName);

    /// @brief The image as Markdown writes it, its file referenced or copied; empty: its file
    ///        is missing (counted), or it cannot be written (failed())
    QString reference(const ImageProperties& image);

    /// @brief Whether an image could not be written (problem())
    [[nodiscard]] bool failed() const { return m_failed; }

    /// @brief Why an image could not be written
    [[nodiscard]] const ExportProblem& problem() const { return m_problem; }

    /// @brief The images written
    [[nodiscard]] int written() const { return m_written; }

    /// @brief The images whose files are missing
    [[nodiscard]] int missing() const { return m_missing; }

    /// @brief The folder of the images copied; empty: none was made
    [[nodiscard]] QString madeFolder() const;

private:
    /// @brief The path of the copy of an image's file, from the Markdown file; empty: none
    QString copied(const ImageProperties& image, const QString& source);

    /// @brief Write the copy of an image's file to the folder of the images: the file itself
    ///        when @p plain (shown as it is), else the picture as the editor shows it
    /// @return Its name; empty: none written
    QString writeCopy(const ImageProperties& image, const QString& source, bool plain);

    /// @brief A name of a file in the folder of the images that no other file has
    QString freeName(const QString& wanted) const;

    const BookExport* m_book;         ///< Not null: the book outlives its images
    ImageStore m_store;               ///< The images of the book
    QString m_folder;                 ///< Of the Markdown file
    QString m_folderName;             ///< Of the images, beside the file
    double m_textWidth = 0.0;         ///< The width of the text of the book's pages, in points
    QHash<QString, QString> m_files;  ///< The file written for each picture (its key)
    QSet<QString> m_takenNames;       ///< The names of the image files, in lower case
    bool m_folderMade = false;        ///< The folder of the images is made
    bool m_failed = false;            ///< An image could not be written (m_problem)
    ExportProblem m_problem;          ///< Why an image could not be written
    int m_written = 0;                ///< The images written
    int m_missing = 0;                ///< The images whose files are missing
};

}  // namespace markdown

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_DETAIL_MARKDOWN_IMAGES_H
