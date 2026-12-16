// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_downloads.cpp
/// @brief NavigatorCoordinator: what is downloaded for the materials with a web address – the
///        title of a page, the copy of a picture – and the writer told when nothing came

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/project_manager.h"
#include "kalahari/gui/detail/navigator_coordinator_internal.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/notifications.h"
#include "kalahari/gui/panels/material_page.h"
#include "kalahari/gui/panels/properties_panel.h"

#include <QStatusBar>
#include <QString>
#include <QUrl>
#include <QWidget>

namespace kalahari::gui {

using navigator::MATERIALS_MESSAGE_MS;

void NavigatorCoordinator::onRequestSaveCopy(const QString& elementId) {
    if (MaterialDownloader::policy() != MaterialDownloader::Policy::Never) {
        download(elementId, true);
    }
}

void NavigatorCoordinator::download(const QString& elementId, bool asked) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr || element->url.isEmpty() || m_downloader->isFetching(elementId)) {
        return;
    }
    const QUrl url(element->url);
    if (asked) {
        m_askedDownloads.insert(elementId);
    } else {
        m_askedDownloads.remove(elementId);
    }
    // A picture once: its copy stays
    if (materialSourceOf(*element) == MaterialSource::WebPicture) {
        if (!element->file.isEmpty()) {
            return;
        }
        m_downloader->fetchPicture(elementId, url);
    } else {
        m_downloader->fetchTitle(elementId, url);
    }
    showDownloading(elementId);
}

void NavigatorCoordinator::setNotifications(NotificationCoordinator* notifications) {
    m_notifications = notifications;
}

void NavigatorCoordinator::sayDownloadFailed(const core::ProjectElement& material,
                                             const QString& error, bool asked) {
    if (asked) {
        //: In Polish: Pobieranie się nie udało
        dialogs::MessageDialog::warning(
            qobject_cast<QWidget*>(parent()), tr("Download Failed"),
            //: %1: why, %2: the address. In Polish: %1\n\nMateriał zachowuje swój adres:
            //: \n%2
            tr("%1\n\nThe material keeps its address:\n%2").arg(error, material.url));
        return;
    }
    // In the background: a notification, which stays until the writer sees it
    //: %1: the material, %2: why. In Polish: Nie pobrano niczego dla „%1”: %2
    const QString text = tr("Nothing was downloaded for \"%1\": %2").arg(material.title, error);
    if (m_notifications != nullptr) {
        //: The title of the notifications of the downloads of the materials. In Polish:
        //: Materiały
        m_notifications->notify(
            {.title = tr("Materials"), .text = text, .kind = Notification::Kind::Warning});
    } else {
        m_statusBar->showMessage(text, MATERIALS_MESSAGE_MS);
    }
}

void NavigatorCoordinator::onDownloadFinished(const MaterialDownloader::Result& result) {
    const auto& pm = m_book;
    const bool asked = m_askedDownloads.remove(result.elementId);
    showDownloading(result.elementId);
    // Deleted or closed meanwhile, or in a book that cannot change now
    const core::ProjectElement* element = pm.findElement(result.elementId);
    if (element == nullptr || element->url != result.url.toString() || pm.isReadOnly()) {
        return;
    }
    if (!result.error.isEmpty()) {
        sayDownloadFailed(*element, result.error, asked);
        return;
    }
    // The material changes with the copy or the title: a copy of its own; the title it has now
    const QString title = element->title;
    const bool changed = result.picture ? element->file.isEmpty() && keepPictureCopy(result, title)
                                        : takePageTitle(result, title, asked);
    if (changed) {
        onMaterialChanged(result.elementId);
        emit documentModified();
    }
}

bool NavigatorCoordinator::keepPictureCopy(const MaterialDownloader::Result& result,
                                           const QString& title) {
    if (!m_book.setMaterialCopy(result.elementId, result.data, result.fileName)) {
        dialogs::MessageDialog::warning(
            qobject_cast<QWidget*>(parent()), tr("Download Failed"),
            //: In Polish: Nie udało się zapisać kopii obrazu w książce. Szczegóły są w
            //: dzienniku programu.
            tr("The copy of the picture could not be saved in the book. The program's log "
               "has the details."));
        return false;
    }
    //: In Polish: Zapisano kopię obrazu: %1
    m_statusBar->showMessage(tr("Copy of the picture saved: %1").arg(title),
                             MATERIALS_MESSAGE_MS);
    return true;
}

bool NavigatorCoordinator::takePageTitle(const MaterialDownloader::Result& result,
                                         const QString& title, bool asked) {
    // The title of the page replaces the one its address gave, not the writer's own
    if (result.title.isEmpty() || result.title == title || title != titleOfAddress(result.url)) {
        if (result.title.isEmpty() && asked) {
            //: %1: the material. In Polish: Program nie znalazł tytułu na stronie
            //: materiału „%1”.
            m_statusBar->showMessage(
                tr("The program found no title on the page of \"%1\".").arg(title),
                MATERIALS_MESSAGE_MS);
        }
        return false;
    }
    if (!m_book.renameElement(result.elementId, result.title)) {
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), tr("Rename Failed"),
                                        tr("Failed to save changes."));
        return false;
    }
    //: In Polish: Tytuł ze strony: %1
    m_statusBar->showMessage(tr("Title from the page: %1").arg(result.title),
                             MATERIALS_MESSAGE_MS);
    return true;
}

void NavigatorCoordinator::showDownloading(const QString& elementId) {
    const bool fetching = m_downloader->isFetching(elementId);
    for (MaterialCardPanel* card : materialCards()) {
        card->page()->setDownloading(elementId, fetching);
    }
    if (MaterialPage* page = m_propertiesPanel->materialPage()) {
        page->setDownloading(elementId, fetching);
    }
}

} // namespace kalahari::gui
