// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_dictionary.cpp
/// @brief ProjectManager: the dictionary of the book and the names of its cards in it

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_dictionary.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_name_index.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/window_editor_provider.h>

#include <QDir>
#include <QSet>

#include <algorithm>
#include <cerrno>
#include <functional>
#include <optional>
#include <utility>

namespace kalahari::core {

using projects::toQString;

const BookDictionary& ProjectManager::bookDictionary() const {
    return m_bookDictionary;
}

bool ProjectManager::changeBookDictionary(const std::function<void(BookDictionary&)>& change) {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        logger.warn("changeBookDictionary: No project is open");
        return false;
    }
    if (refusesChange("changeBookDictionary")) {
        return false;
    }
    if (!m_bookDictionaryRead) {
        logger.warn("changeBookDictionary: The file of the dictionary could not be read, so it "
                    "is not written over");
        return false;
    }
    BookDictionary changed = m_bookDictionary;
    change(changed);
    if (changed.toJson() == m_bookDictionary.toJson()) {
        return true;
    }
    QString problem;
    if (!changed.save(bookDictionaryPath(), &problem)) {
        logger.warn("changeBookDictionary: {}", problem.toStdString());
        return false;
    }
    m_bookDictionary = std::move(changed);
    m_cardNames.reset();
    emit bookDictionaryChanged();
    return true;
}

void ProjectManager::sayIfCard(const KindRef& kind, const QString& elementId) {
    if (kind && kind.kind->isCard()) {
        emit cardAdded(elementId);
    }
}

void ProjectManager::releaseCardNames(const QSet<QString>& removedIds) {
    // The names stay in the dictionary, without their cards (a book whose dictionary could not
    // be read keeps its file)
    const bool named = std::ranges::any_of(m_bookDictionary.names(),
                                           [&removedIds](const DictionaryName& name) {
                                               return removedIds.contains(name.card);
                                           });
    if (!named || !m_bookDictionaryRead) {
        return;
    }
    changeBookDictionary([&removedIds](BookDictionary& dictionary) {
        const QList<DictionaryName> names = dictionary.names();
        for (DictionaryName name : names) {
            if (removedIds.contains(name.card)) {
                name.card.clear();
                dictionary.putName(std::move(name));
            }
        }
    });
}

const CardNameIndex& ProjectManager::cardNames() const {
    if (!m_cardNames) {
        m_cardNames.emplace(m_bookDictionary);
    }
    return *m_cardNames;
}

QString ProjectManager::bookDictionaryPath() const {
    if (!m_project) {
        return {};
    }
    return QDir(toQString(m_projectPath)).filePath(BookDictionary::fileName());
}

}  // namespace kalahari::core
