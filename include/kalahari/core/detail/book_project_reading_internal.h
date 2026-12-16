// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_project_reading_internal.h
/// @brief What the readers of the .klh file share (not part of BookProject's API): the fields of
///        a JSON object, what the file has given so far and the elements of a list

#ifndef KALAHARI_CORE_DETAIL_BOOK_PROJECT_READING_INTERNAL_H
#define KALAHARI_CORE_DETAIL_BOOK_PROJECT_READING_INTERNAL_H

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace kalahari::core::klh {

// ---------------------------------------------------------------------------------------------
// Defined in book_project_reading.cpp
// ---------------------------------------------------------------------------------------------

/// @brief Whether @p path is a path inside the project folder, with "/" between folders:
/// "book/chapter_001.kchapter"
[[nodiscard]] bool isPathInside(const QString& path);

/// @brief The kind with its package of @p value, "kalahari.base:chapter"; nullopt for another
/// value
[[nodiscard]] std::optional<KindReference> readKindReference(const QJsonValue& value);

/// @brief What is wrong with a value that is not a kind with its package
[[nodiscard]] QString kindReferenceProblem();

/// @brief Fields of one JSON object; the fields that nothing takes are the extra fields
class Fields {
public:
    /// @brief The fields of @p object of field @p field ("books[0]"), whose problems go to
    /// @p problems
    Fields(QJsonObject object, QString field, QStringList& problems);

    /// @brief Field of @p key: "books[0].title"
    [[nodiscard]] QString path(const char* key) const;

    /// @brief Report the problem @p message of the field of @p key
    void problem(const char* key, const QString& message);

    /// @brief Value of @p key; undefined when the object does not have it
    [[nodiscard]] QJsonValue take(const char* key);

    /// @brief String of @p key; empty when the object does not have it
    [[nodiscard]] QString string(const char* key, bool required = false);

    /// @brief Text of @p key, one of @p names; empty when the object does not have it or has
    /// another text (a problem that lists @p names)
    [[nodiscard]] QString oneOf(const char* key, const QStringList& names);

    /// @brief True or false of @p key; @p fallback when the object does not have it
    [[nodiscard]] bool boolean(const char* key, bool fallback);

    /// @brief Whole number of @p key, @p least or more; nullopt when the object does not have
    /// it (a problem when it is @p required) or has another value
    [[nodiscard]] std::optional<int> number(const char* key, int least = 0,
                                            bool required = false);

    /// @brief Date and time in ISO 8601 of @p key; invalid when the object does not have it
    [[nodiscard]] QDateTime dateTime(const char* key);

    /// @brief List of @p key; empty when the object does not have it
    [[nodiscard]] QJsonArray array(const char* key);

    /// @brief Object of @p key; nullopt when the object does not have it or has another value
    [[nodiscard]] std::optional<QJsonObject> object(const char* key);

    /// @brief Note in @p owners that the @p what @p value of @p key (an id, a file) is this
    /// object's; a problem when it is already another one's
    /// @param owners The field of each value read so far
    void claim(const char* key, const QString& value, QHash<QString, QString>& owners,
               const char* what);

    /// @brief Fields that nothing took
    [[nodiscard]] const QJsonObject& rest() const { return m_rest; }

private:
    QJsonObject m_rest;
    QString m_field;
    QStringList* m_problems;
};

/// @brief What the file has given so far, each with the field that has it: the ids and files
/// of the elements, the ids and folders of the books
struct Seen {
    QHash<QString, QString> ids;      ///< Ids of the elements
    QHash<QString, QString> files;    ///< Files of the elements
    QHash<QString, QString> bookIds;  ///< Ids of the books
    QHash<QString, QString> folders;  ///< Folders of the books
};

// ---------------------------------------------------------------------------------------------
// Defined in book_project_reading_elements.cpp
// ---------------------------------------------------------------------------------------------

/// @brief The elements of list @p array of field @p field, with the elements inside them
[[nodiscard]] QList<ProjectElement> readElements(const QJsonArray& array, const QString& field,
                                                 Seen& seen, QStringList& problems);

/// @brief A file of a book outside its text: an id, a title and a file, without a kind and a
/// status
[[nodiscard]] ProjectElement readBookFile(const QJsonValue& value, const QString& field,
                                          Seen& seen, QStringList& problems);

}  // namespace kalahari::core::klh

#endif  // KALAHARI_CORE_DETAIL_BOOK_PROJECT_READING_INTERNAL_H
