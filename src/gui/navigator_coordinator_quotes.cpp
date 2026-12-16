// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_quotes.cpp
/// @brief NavigatorCoordinator: the quotes of the sources – a new one on its card, one from the
///        words selected in a preview, put into the chapter open last

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/dialogs/link_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/new_quote_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/source_names.h"

#include <QDialog>
#include <QHash>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <optional>

namespace kalahari::gui {

namespace {

/// How long the status bar says that a quote was added
constexpr int QUOTE_MESSAGE_MS = 2000;

}  // namespace

void NavigatorCoordinator::onRequestNewQuote(const QString& sourceId) {
    const core::ProjectElement* source = m_book.findElement(sourceId);
    if (source == nullptr) {
        return;
    }
    const QString page = source->lastPage > 0 ? QString::number(source->lastPage) : QString();
    const QString elementId = addQuote(sourceId, QString(), page, {});
    if (elementId.isEmpty()) {
        return;
    }
    // The writer types its words on its card
    onRequestOpenMaterialCard(elementId, true);
}

EditorPanel* NavigatorCoordinator::lastChapter() const {
    if (m_centralTabs == nullptr || m_lastChapterId.isEmpty()) {
        return nullptr;
    }
    return DocumentWindows::of(*m_centralTabs).pageOf<EditorPanel>(m_lastChapterId);
}

void NavigatorCoordinator::onRequestQuoteFromPreview(const QString& sourceId, const QString& text,
                                                     const QString& page) {
    const auto& pm = m_book;
    const core::ProjectElement* source = pm.findElement(sourceId);
    if (source == nullptr || !pm.canChange()) {
        return;
    }
    // The chapter in front last, while it is open
    EditorPanel* chapter = lastChapter();
    const core::ProjectElement* chapterElement =
        chapter != nullptr ? pm.findElement(m_lastChapterId) : nullptr;
    if (chapterElement == nullptr) {
        chapter = nullptr;
    }
    dialogs::NewQuoteDialog dialog(
        text, page, SourceNames::shortName(source->source, source->title), source->title,
        chapterElement != nullptr ? chapterElement->title : QString(),
        chapter != nullptr && !chapter->getBookEditor()->isReadOnly(),
        qobject_cast<QWidget*>(parent()));
    if (dialog.exec() == QDialog::Accepted) {
        addQuoteFrom(dialog, sourceId, chapter, chapterElement);
    }
}

void NavigatorCoordinator::addQuoteFrom(const dialogs::NewQuoteDialog& dialog,
                                        const QString& sourceId, EditorPanel* chapter,
                                        const core::ProjectElement* chapterElement) {
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());
    const QString words = dialog.text();
    const QString quotePage = dialog.page();
    QStringList links;
    if (dialog.link() == dialogs::NewQuoteDialog::Link::Chapter && chapterElement != nullptr) {
        links << chapterElement->id;
    }
    const QString elementId = addQuote(sourceId, words, quotePage, links);
    if (elementId.isEmpty()) {
        return;
    }
    if (dialog.link() == dialogs::NewQuoteDialog::Link::Other) {
        if (const auto chosen = dialogs::chooseLinks(pm, elementId, QString(), window)) {
            if (pm.setLinks(elementId, *chosen)) {
                onMaterialChanged(elementId);
            } else {
                dialogs::MessageDialog::warning(window, tr("Links Not Saved"),
                                                tr("Failed to save changes."));
            }
        }
    }
    // Into the chapter where its cursor is, which comes to the front with the keys
    if (dialog.insertIntoChapter() && chapter != nullptr) {
        DocumentWindows::of(*m_centralTabs).showPage(chapter);
        editor::BookEditor* bookEditor = chapter->getBookEditor();
        bookEditor->insertText(SourceNames::quotedWithReference(pm, sourceId, words, quotePage));
        bookEditor->setFocus(Qt::OtherFocusReason);
    }
}

QString NavigatorCoordinator::addQuote(const QString& sourceId, const QString& text,
                                       const QString& page, const QStringList& links) {
    auto& pm = m_book;
    const core::ProjectElement* source = pm.findElement(sourceId);
    if (source == nullptr || !pm.canChange()) {
        return {};
    }
    const core::KindRef kind = core::ProjectManager::installedBookTypes().findKind(
        QString::fromLatin1(core::ProjectManager::BASE_PACKAGE),
        QString::fromLatin1(core::MaterialKinds::QUOTE));
    if (!core::ProjectManager::canAdd(kind)) {
        core::Logger::getInstance().warn("NavigatorCoordinator: The book has no quotes");
        return {};
    }
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(kind)}};
    const QString sourceTitle = source->source.value(core::SourceDescription::TITLE).isEmpty()
                                    ? source->title
                                    : source->source.value(core::SourceDescription::TITLE);
    core::NewMaterial quote;
    //: The title of a new quote from a source: %1 the title of the source. In Polish: Cytat z:
    //: %1
    quote.title = tr("Quote from: %1").arg(sourceTitle);
    quote.description = text;
    quote.quote.source = sourceId;
    quote.quote.page = page;
    quote.links = links;
    QString elementId = pm.addMaterial(quote, kind);
    if (elementId.isEmpty()) {
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()),
                                        core::fillWords(tr("Add {Kind} Failed"), nouns),
                                        tr("Failed to save changes."));
        return {};
    }
    showAdded(elementId, quote.title);
    m_statusBar->showMessage(core::fillWords(tr("{Kind} added: %1"), nouns).arg(quote.title),
                             QUOTE_MESSAGE_MS);
    // The source shows it among its quotes
    onMaterialChanged(elementId);
    emit documentModified();
    return elementId;
}

} // namespace kalahari::gui
