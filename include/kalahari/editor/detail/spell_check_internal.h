// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spell_check_internal.h
/// @brief The parts of the spell check its sources share: the dictionary files, the lock of
///        Hunspell and the writer's own words (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_SPELL_CHECK_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_SPELL_CHECK_INTERNAL_H

#include <kalahari/editor/spell_check_service.h>

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>

#include <mutex>

namespace kalahari::editor {

/// @brief The writer's own words, shared by the services of documents in different languages
struct SpellCheckService::OwnWords {
    QString file;                        ///< Where the user dictionary is kept (empty: nowhere)
    QSet<QString> userWords;             ///< The user dictionary
    QSet<QString> ignoredWords;          ///< The words ignored until the application closes
    QList<SpellCheckService*> services;  ///< The services checking with them
};

namespace spell_check {

/// @brief The folder with a dictionary's .aff and .dic files, or empty
QString folderOf(const QString& dictionary);

/// @brief A file's path as Hunspell opens it
QByteArray hunspellPath(const QString& path);

/// @brief Held while a dictionary is made or destroyed
///
/// Hunspell keeps tables shared by all its dictionaries, with a count of the dictionaries
/// using them that is not safe across threads: the dictionaries of all the services are
/// made and destroyed one at a time.
std::mutex& hunspellMutex();

}  // namespace spell_check

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_DETAIL_SPELL_CHECK_INTERNAL_H
