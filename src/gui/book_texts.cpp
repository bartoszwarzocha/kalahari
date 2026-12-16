// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_texts.cpp
/// @brief The texts of the open book in reading order, and the saved text of one not open

#include "kalahari/gui/book_texts.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/chapter_versions.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"

#include <QFileInfo>

#include <algorithm>
#include <optional>
#include <vector>

namespace kalahari::gui {

namespace {

/// The text elements of a list and the groups in it, in reading order (with @p spreads the
/// spreads among them)
void collectTexts(const core::ProjectManager& projects,
                  const QList<core::ProjectElement>& elements, core::BookPlace place,
                  const core::KindRef& mainKind, bool spreads,
                  std::vector<BookTextElement>& texts) {
    for (const core::ProjectElement& element : elements) {
        if (!element.file.isEmpty() &&
            core::ProjectManager::formOf(element) == core::ElementForm::Text) {
            const bool chapter = place == core::BookPlace::Main && mainKind &&
                                 core::ProjectManager::kindOf(element).kind == mainKind.kind;
            texts.push_back({.element=&element, .place=place, .chapter=chapter, .spread=false});
        } else if (spreads && core::ProjectManager::isSpread(element)) {
            texts.push_back({.element=&element, .place=place, .chapter=false, .spread=true});
        }
        collectTexts(projects, element.elements, place, mainKind, spreads, texts);
    }
}

}  // namespace

std::vector<BookTextElement> bookTextElements(const core::ProjectManager& book,
                                              const core::ProjectBook* volume, bool spreads) {
    std::vector<BookTextElement> texts;
    const core::ProjectBook* opened = volume;
    if (opened == nullptr && book.isProjectOpen()) {
        opened = book.book();
    }
    if (opened == nullptr) {
        return texts;
    }
    const core::KindRef mainKind = book.mainTextKind();
    collectTexts(book, opened->frontElements, core::BookPlace::Front, mainKind, spreads, texts);
    collectTexts(book, opened->mainElements, core::BookPlace::Main, mainKind, spreads, texts);
    collectTexts(book, opened->backElements, core::BookPlace::Back, mainKind, spreads, texts);
    return texts;
}

const core::ProjectBook* volumeOfText(const core::ProjectManager& book, const QString& elementId) {
    if (!book.isProjectOpen()) {
        return nullptr;
    }
    const core::ProjectBook* own = elementId.isEmpty() ? nullptr : book.bookOf(elementId);
    return own != nullptr ? own : book.book();
}

std::optional<QString> savedTextIfChanged(const core::ProjectManager& book,
                                          const QString& elementId, QString& signature) {
    // The unsaved text the program keeps, else its file: read again only when it changed
    const std::vector<QString> dirty = book.getDirtyElements();
    const bool unsaved = std::find(dirty.cbegin(), dirty.cend(), elementId) != dirty.cend();
    QString now;
    QString kml;
    if (unsaved) {
        kml = book.chapterText(elementId);
        now = QStringLiteral("text:%1:%2").arg(qHash(kml)).arg(kml.size());
    } else if (const core::ProjectElement* element = book.findElement(elementId)) {
        const QFileInfo file(book.filePathOf(*element));
        now = QStringLiteral("file:%1:%2")
                  .arg(file.lastModified().toMSecsSinceEpoch())
                  .arg(file.size());
    }
    if (!now.isEmpty() && now == signature) {
        return std::nullopt;
    }
    signature = now;
    return unsaved ? kml : book.chapterText(elementId);
}

void keepVersionBeforeReplaceAll(core::ProjectManager& book, const QString& elementId,
                                 const QString& kml, const QString& found,
                                 const QString& replacement, int count) {
    const auto& settings = core::SettingsManager::getInstance();
    if (!book.canChange() ||
        !settings.get<bool>(core::ChapterVersions::ENABLED_SETTING) ||
        !settings.get<bool>(core::ChapterVersions::BEFORE_REPLACE_ALL_SETTING)) {
        return;
    }
    const core::ProjectManager::VersionKept kept =
        book.keepVersion(elementId, kml,
                             {.origin = core::VersionOrigin::ReplaceAll,
                              .found = found,
                              .replacement = replacement,
                              .replaced = count});
    if (kept == core::ProjectManager::VersionKept::Failed) {
        core::Logger::getInstance().warn("No version of {} was kept before Replace All",
                                         elementId.toStdString());
    }
}

}  // namespace kalahari::gui
