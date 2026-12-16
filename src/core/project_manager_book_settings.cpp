// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_book_settings.cpp
/// @brief ProjectManager: the settings of the book in its .klh file – sections,
///        captions, footnotes, names, paragraph styles, sets of list formats, own fields,
///        language and the data of its e-book

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <cerrno>
#include <memory>
#include <optional>

namespace kalahari::core {

bool ProjectManager::setSections(const BookSections& sections) {
    ProjectBook* current = book();
    if (current == nullptr) {
        Logger::getInstance().warn("setSections: No project is open");
        return false;
    }
    if (refusesChange("setSections")) {
        return false;
    }
    const BookSections previous = current->sections();
    const QJsonObject previousExtra = current->sectionNamesExtra;
    current->setSections(sections);
    if (!saveManifest()) {
        current->setSections(previous);
        current->sectionNamesExtra = previousExtra;
        return false;
    }
    return true;
}

std::optional<BookCaptions> ProjectManager::bookCaptions() const {
    const ProjectBook* current = book();
    return current != nullptr ? current->captions : std::nullopt;
}

bool ProjectManager::setBookCaptions(const BookCaptions& captions) {
    ProjectBook* current = book();
    if (current == nullptr) {
        Logger::getInstance().warn("setBookCaptions: No project is open");
        return false;
    }
    if (refusesChange("setBookCaptions")) {
        return false;
    }
    if (current->captions == captions) {
        return true;
    }
    const std::optional<BookCaptions> previous = current->captions;
    current->captions = captions;
    if (!saveManifest()) {
        current->captions = previous;
        return false;
    }
    emit bookCaptionsChanged();
    return true;
}

std::optional<BookFootnotes> ProjectManager::bookFootnotes() const {
    const ProjectBook* current = book();
    return current != nullptr ? current->footnotes : std::nullopt;
}

bool ProjectManager::setBookFootnotes(const BookFootnotes& footnotes) {
    ProjectBook* current = book();
    if (current == nullptr) {
        Logger::getInstance().warn("setBookFootnotes: No project is open");
        return false;
    }
    if (refusesChange("setBookFootnotes")) {
        return false;
    }
    if (current->footnotes == footnotes) {
        return true;
    }
    const std::optional<BookFootnotes> previous = current->footnotes;
    current->footnotes = footnotes;
    if (!saveManifest()) {
        current->footnotes = previous;
        return false;
    }
    emit bookFootnotesChanged();
    return true;
}

bool ProjectManager::setBookName(const QString& name) {
    ProjectBook* current = book();
    if (current == nullptr) {
        Logger::getInstance().warn("setBookName: No project is open");
        return false;
    }
    if (refusesChange("setBookName")) {
        return false;
    }
    const QString previous = current->name;
    current->name = name.trimmed();
    if (!saveManifest()) {
        current->name = previous;
        return false;
    }
    return true;
}

bool ProjectManager::setWorkshopName(const QString& name) {
    if (!m_project) {
        Logger::getInstance().warn("setWorkshopName: No project is open");
        return false;
    }
    if (refusesChange("setWorkshopName")) {
        return false;
    }
    const QString previous = m_project->workshop.name;
    m_project->workshop.name = name.trimmed();
    if (!saveManifest()) {
        m_project->workshop.name = previous;
        return false;
    }
    return true;
}

bool ProjectManager::setWorkshopGrouped(bool grouped) {
    if (!m_project) {
        Logger::getInstance().warn("setWorkshopGrouped: No project is open");
        return false;
    }
    if (refusesChange("setWorkshopGrouped")) {
        return false;
    }
    const bool previous = m_project->workshop.grouped;
    m_project->workshop.grouped = grouped;
    if (!saveManifest()) {
        m_project->workshop.grouped = previous;
        return false;
    }
    return true;
}

QList<BookParagraphStyle> ProjectManager::paragraphStyles() const {
    return m_project ? m_project->paragraphStyles : QList<BookParagraphStyle>();
}

bool ProjectManager::setParagraphStyles(const QList<BookParagraphStyle>& styles) {
    if (!m_project) {
        Logger::getInstance().warn("setParagraphStyles: No project is open");
        return false;
    }
    if (refusesChange("setParagraphStyles")) {
        return false;
    }
    if (m_project->paragraphStyles == styles) {
        return true;
    }
    const QList<BookParagraphStyle> previous = m_project->paragraphStyles;
    m_project->paragraphStyles = styles;
    if (!saveManifest()) {
        m_project->paragraphStyles = previous;
        return false;
    }
    emit paragraphStylesChanged();
    return true;
}

QList<BookListSet> ProjectManager::listSets() const {
    return m_project ? m_project->listSets : QList<BookListSet>{};
}

bool ProjectManager::setListSets(const QList<BookListSet>& sets) {
    if (!m_project) {
        Logger::getInstance().warn("setListSets: No project is open");
        return false;
    }
    if (m_project->listSets == sets) {
        return true;
    }
    if (refusesChange("setListSets")) {
        return false;
    }
    const QList<BookListSet> previous = m_project->listSets;
    m_project->listSets = sets;
    if (!saveManifest()) {
        m_project->listSets = previous;
        return false;
    }
    emit listSetsChanged();
    return true;
}

QList<BookCustomField> ProjectManager::bookCustomFields(const QString& bookId) const {
    if (!m_project) {
        return {};
    }
    if (bookId.isEmpty()) {
        const ProjectBook* current = book();
        return current != nullptr ? current->customFields : QList<BookCustomField>{};
    }
    const qsizetype index = m_project->bookIndex(bookId);
    return index >= 0 ? m_project->books.at(index).customFields : QList<BookCustomField>{};
}

QList<BookCustomField> ProjectManager::seriesCustomFields() const {
    return m_project ? m_project->seriesFields : QList<BookCustomField>{};
}

QMap<QString, QString> ProjectManager::seriesFieldValues(const QString& bookId) const {
    if (!m_project) {
        return {};
    }
    if (bookId.isEmpty()) {
        const ProjectBook* current = book();
        return current != nullptr ? current->seriesFieldValues : QMap<QString, QString>{};
    }
    const qsizetype index = m_project->bookIndex(bookId);
    return index >= 0 ? m_project->books.at(index).seriesFieldValues : QMap<QString, QString>{};
}

bool ProjectManager::setCustomFields(const QList<BookCustomField>& bookFields,
                                     const QList<BookCustomField>& seriesFields,
                                     const QMap<QString, QString>& seriesValues,
                                     const QString& bookId) {
    ProjectBook* target = book();
    if (target == nullptr) {
        Logger::getInstance().warn("setCustomFields: No project is open");
        return false;
    }
    if (!bookId.isEmpty()) {
        const qsizetype index = m_project->bookIndex(bookId);
        if (index < 0) {
            Logger::getInstance().warn("setCustomFields: No book {}", bookId.toStdString());
            return false;
        }
        target = &m_project->books[index];
    }
    if (target->customFields == bookFields && m_project->seriesFields == seriesFields &&
        target->seriesFieldValues == seriesValues) {
        return true;
    }
    if (refusesChange("setCustomFields")) {
        return false;
    }
    const QList<BookCustomField> previousBook = target->customFields;
    const QList<BookCustomField> previousSeries = m_project->seriesFields;
    const QMap<QString, QString> previousValues = target->seriesFieldValues;
    target->customFields = bookFields;
    m_project->seriesFields = seriesFields;
    target->seriesFieldValues = seriesValues;
    if (!saveManifest()) {
        target->customFields = previousBook;
        m_project->seriesFields = previousSeries;
        target->seriesFieldValues = previousValues;
        return false;
    }
    emit customFieldsChanged();
    return true;
}

QString ProjectManager::bookLanguage() const {
    const ProjectBook* current = book();
    return current != nullptr ? current->language : QString();
}

bool ProjectManager::setBookPublication(const QString& isbn, const QString& publisher,
                                        const QString& bookId) {
    ProjectBook* current = book();
    if (current == nullptr) {
        Logger::getInstance().warn("setBookPublication: No project is open");
        return false;
    }
    if (!bookId.isEmpty()) {
        const qsizetype index = m_project->bookIndex(bookId);
        if (index < 0) {
            Logger::getInstance().warn("setBookPublication: No book {}", bookId.toStdString());
            return false;
        }
        current = &m_project->books[index];
    }
    if (current->isbn == isbn && current->publisher == publisher) {
        return true;
    }
    if (refusesChange("setBookPublication")) {
        return false;
    }
    const QString previousIsbn = current->isbn;
    const QString previousPublisher = current->publisher;
    current->isbn = isbn;
    current->publisher = publisher;
    if (!saveManifest()) {
        current->isbn = previousIsbn;
        current->publisher = previousPublisher;
        return false;
    }
    return true;
}

}  // namespace kalahari::core
