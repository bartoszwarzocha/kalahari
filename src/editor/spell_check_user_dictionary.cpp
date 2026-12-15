// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spell_check_user_dictionary.cpp
/// @brief The writer's own words of the spell check: the user dictionary and the words
///        ignored

#include "kalahari/editor/detail/spell_check_internal.h"  // IWYU pragma: keep (OwnWords complete)

#include <kalahari/editor/spell_check_service.h>

#include <kalahari/core/logger.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QTextStream>

#include <utility>

namespace kalahari::editor {

void SpellCheckService::setUserDictionaryFile(const QString& path)
{
    m_ownWords->file = path;
    QSet<QString> words;
    QFile file(path);
    if (!path.isEmpty() && file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&file);
        in.setEncoding(QStringConverter::Utf8);
        while (!in.atEnd()) {
            const QString line = in.readLine().trimmed();
            if (!line.isEmpty() && !line.startsWith(QLatin1Char('#'))) {
                words.insert(line);
            }
        }
        core::Logger::getInstance().debug("SpellCheckService: {} words in the user dictionary",
                                          words.size());
    }
    if (words != m_ownWords->userWords) {
        m_ownWords->userWords = std::move(words);
        emitOwnWordsChanged();
    }
}

QString SpellCheckService::userDictionaryFile() const
{
    return m_ownWords->file;
}

void SpellCheckService::addToUserDictionary(const QString& word)
{
    const QString added = word.trimmed();
    if (added.isEmpty() || m_ownWords->userWords.contains(added)) {
        return;
    }
    m_ownWords->userWords.insert(added);
    saveUserDictionary();
    emitOwnWordsChanged();
}

void SpellCheckService::removeFromUserDictionary(const QString& word)
{
    if (m_ownWords->userWords.remove(word.trimmed())) {
        saveUserDictionary();
        emitOwnWordsChanged();
    }
}

void SpellCheckService::setUserDictionaryWords(const QStringList& words)
{
    QSet<QString> kept;
    for (const QString& word : words) {
        const QString trimmed = word.trimmed();
        if (!trimmed.isEmpty()) {
            kept.insert(trimmed);
        }
    }
    if (kept != m_ownWords->userWords) {
        m_ownWords->userWords = std::move(kept);
        saveUserDictionary();
        emitOwnWordsChanged();
    }
}

bool SpellCheckService::isInUserDictionary(const QString& word) const
{
    return m_ownWords->userWords.contains(word);
}

QStringList SpellCheckService::userDictionaryWords() const
{
    const QSet<QString>& userWords = m_ownWords->userWords;
    QStringList words(userWords.cbegin(), userWords.cend());
    words.sort();
    return words;
}

void SpellCheckService::ignoreWord(const QString& word)
{
    const QString ignored = word.trimmed();
    if (ignored.isEmpty() || m_ownWords->ignoredWords.contains(ignored)) {
        return;
    }
    m_ownWords->ignoredWords.insert(ignored);
    emitOwnWordsChanged();
}

bool SpellCheckService::isIgnored(const QString& word) const
{
    return m_ownWords->ignoredWords.contains(word);
}

void SpellCheckService::saveUserDictionary() const
{
    const QString& path = m_ownWords->file;
    if (path.isEmpty()) {
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());

    // Written whole, in place of the old file only when it is complete
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        core::Logger::getInstance().error("SpellCheckService: Cannot write the user dictionary {}",
                                          path.toStdString());
        return;
    }
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    out << "# Kalahari user dictionary: one word per line, UTF-8\n";
    for (const QString& word : userDictionaryWords()) {
        out << word << '\n';
    }
    out.flush();
    if (!file.commit()) {
        core::Logger::getInstance().error("SpellCheckService: Cannot write the user dictionary {}",
                                          path.toStdString());
    }
}

}  // namespace kalahari::editor
