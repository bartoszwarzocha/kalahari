// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_materials.cpp
/// @brief NavigatorCoordinator: the materials of the Workshop open – on their cards, in their
///        previews, in the browser or in the system's program, by their links – and shown again
///        when they change

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/panels/image_preview_panel.h"
#include "kalahari/gui/panels/material_page.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/pdf_files.h"
#include "kalahari/gui/utils/file_location.h"

#include <QDir>
#include <QHash>
#include <QList>
#include <QStatusBar>
#include <QString>
#include <QTabWidget>
#include <QUrl>
#include <QWidget>

#include <algorithm>
#include <optional>
#include <string>

namespace kalahari::gui {

namespace {

/// How long the status bar says that a file has not the page asked for
constexpr int NO_PAGE_MESSAGE_MS = 3000;

/// Whether a web page, or a picture on the web without a copy, opens on its card as the
/// settings say; else in the browser, as the program shows no web pages
bool opensPagesOnCard() {
    return core::SettingsManager::getInstance().get<std::string>(
               NavigatorPanel::OPEN_PAGES_SETTING, "browser") == "card";
}

/// Whether the file @p path of a material opens on its preview tab: a PDF file, unless the
/// settings say the system program or the program has no preview of PDF files; a picture, also
/// the copy of one from the web, unless the settings say the system program (its preview also
/// says why it shows none). The program has no preview of the other files.
bool opensInPreview(const QString& path) {
    if (PdfFiles::isPdf(path)) {
        return PdfFiles::opensInPreview();
    }
    return core::SettingsManager::getInstance().get<std::string>(
               NavigatorPanel::OPEN_MATERIALS_SETTING, "card") != "system" &&
           MaterialFile::of(path).picture;
}

}  // namespace

void NavigatorCoordinator::onRequestOpenMaterial(const QString& elementId) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr) {
        core::Logger::getInstance().warn("NavigatorCoordinator: No material to open: {}",
                                         elementId.toStdString());
        return;
    }
    // A material without a file and an address has nothing to open elsewhere: its card
    const MaterialSource source = materialSourceOf(*element);
    const bool webPage = source == MaterialSource::Page ||
                         (source == MaterialSource::WebPicture && element->file.isEmpty());
    if (source == MaterialSource::None || (webPage && opensPagesOnCard())) {
        onRequestOpenMaterialCard(elementId);
    } else if (webPage) {
        onRequestOpenInBrowser(elementId);
    } else if (opensInPreview(m_book.filePathOf(*element))) {
        onRequestPreview(elementId);
    } else {
        onRequestOpenWithSystem(elementId);
    }
}

void NavigatorCoordinator::onRequestOpenMaterialCard(const QString& elementId,
                                                     bool description) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr || !core::ProjectManager::isMaterial(*element)) {
        return;
    }
    const QList<MaterialCardPanel*> cards = materialCards();
    const auto open = std::ranges::find_if(cards, [&elementId](const MaterialCardPanel* card) {
        return card->elementId() == elementId;
    });
    MaterialCardPanel* card = open != cards.end() ? *open : newMaterialCard(*element);
    m_centralTabs->setCurrentWidget(card);
    if (description) {
        card->page()->focusDescription();
    } else {
        card->page()->focusFirstField();
    }
}

MaterialCardPanel* NavigatorCoordinator::newMaterialCard(const core::ProjectElement& material) {
    auto* card = new MaterialCardPanel(m_book, material.id, m_centralTabs);
    MaterialPage* page = card->page();
    connect(page, &MaterialPage::requestPreview, this, &NavigatorCoordinator::onRequestPreview);
    connect(page, &MaterialPage::requestOpenWithSystem, this,
            &NavigatorCoordinator::onRequestOpenWithSystem);
    connect(page, &MaterialPage::requestOpenLink, this, &NavigatorCoordinator::onRequestOpenLink);
    connect(page, &MaterialPage::requestOpenInBrowser, this,
            &NavigatorCoordinator::onRequestOpenInBrowser);
    connect(page, &MaterialPage::requestSaveCopy, this,
            &NavigatorCoordinator::onRequestSaveCopy);
    connect(page, &MaterialPage::changed, this, &NavigatorCoordinator::onMaterialChanged);
    connect(page, &MaterialPage::message, this,
            [this](const QString& text) { m_statusBar->showMessage(text, STATUS_MESSAGE_MS); });
    connect(page, &MaterialPage::requestOpenCard, this,
            [this](const QString& id) { onRequestOpenMaterialCard(id); });
    connect(page, &MaterialPage::requestNewQuote, this,
            &NavigatorCoordinator::onRequestNewQuote);
    connect(page, &MaterialPage::requestSourceSettings, this,
            &NavigatorCoordinator::sourceSettingsRequested);
    connect(page, &MaterialPage::requestShowPage, this,
            &NavigatorCoordinator::onRequestShowPage);
    page->setDownloading(material.id, m_downloader->isFetching(material.id));
    m_centralTabs->addTab(
        card, core::ArtProvider::getInstance().getIcon(card->property("tabIconId").toString()),
        material.title);
    return card;
}

void NavigatorCoordinator::onRequestOpenInBrowser(const QString& elementId) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr || element->url.isEmpty()) {
        return;
    }
    if (!openInBrowser(QUrl(element->url))) {
        const QHash<QString, core::KindWords> nouns{
            {QStringLiteral("kind"), wordsOf(m_book, *element)}};
        dialogs::MessageDialog::warning(
            qobject_cast<QWidget*>(parent()), core::fillWords(tr("Open {Kind} Failed"), nouns),
            //: %1: the web address. In Polish: System nie otworzył adresu:\n%1
            tr("The system could not open the address:\n%1").arg(element->url));
        return;
    }
    m_statusBar->showMessage(tr("Opened: %1").arg(element->title), STATUS_MESSAGE_MS);
}

void NavigatorCoordinator::onRequestOpenWithSystem(const QString& elementId) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr) {
        core::Logger::getInstance().warn("NavigatorCoordinator: No material to open: {}",
                                         elementId.toStdString());
        return;
    }

    const QString path = m_book.filePathOf(*element);
    if (!openWithSystem(path)) {
        const QHash<QString, core::KindWords> nouns{
            {QStringLiteral("kind"), wordsOf(m_book, *element)}};
        //: In Polish: Nie udało się otworzyć {kind:genitive}
        const QString heading = core::fillWords(tr("Open {Kind} Failed"), nouns);
        //: %1: the file. In Polish: System nie otworzył pliku:\n%1
        const QString text =
            tr("The system could not open the file:\n%1").arg(QDir::toNativeSeparators(path));
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), heading, text);
        return;
    }
    m_statusBar->showMessage(tr("Opened: %1").arg(element->title), STATUS_MESSAGE_MS);
}

void NavigatorCoordinator::onRequestOpenLink(const QString& link) {
    const core::BookProject* project = m_book.project();
    if (project == nullptr) {
        return;
    }
    if (const std::optional<core::BookPlace> section = project->linkedSection(link)) {
        m_navigatorPanel->revealSection(*section);
        return;
    }
    const core::ProjectElement* element = m_book.findElement(link);
    if (element == nullptr) {
        return;
    }
    if (core::ProjectManager::isMaterial(*element)) {
        onRequestOpenMaterial(link);
        return;
    }
    // Shown where it is in the book; a text opens in the editor too, an element of a module
    // on its tab
    m_navigatorPanel->revealElement(link);
    if (core::ProjectManager::formOf(*element) != core::ElementForm::Group) {
        onElementSelected(link, element->title);
    }
}

void NavigatorCoordinator::onMaterialChanged(const QString& elementId) {
    // A quote shows among the quotes of its source, with its words
    const core::ProjectElement* element = m_book.findElement(elementId);
    const QString source = element != nullptr ? element->quote.source : QString();
    for (MaterialCardPanel* card : materialCards()) {
        if (!source.isEmpty() && card->elementId() == source) {
            card->refresh();
        }
        if (card->elementId() == elementId) {
            card->refresh();
            m_centralTabs->setTabIcon(
                m_centralTabs->indexOf(card),
                core::ArtProvider::getInstance().getIcon(card->property("tabIconId").toString()));
        }
    }
    // Its preview shows its bookmarks
    for (PreviewPanel* preview : previews()) {
        if (preview->elementId() == elementId) {
            preview->refresh();
        }
    }
    refreshTabTitle(elementId);
    // Only what shows the material: a download ends while the writer types in the panel
    m_propertiesPanel->refreshMaterial(elementId);
    m_navigatorPanel->refreshItem(elementId);
    emit materialChanged(elementId);
}

QList<MaterialCardPanel*> NavigatorCoordinator::materialCards() const {
    QList<MaterialCardPanel*> cards;
    for (int i = 0; i < m_centralTabs->count(); ++i) {
        if (auto* card = qobject_cast<MaterialCardPanel*>(m_centralTabs->widget(i))) {
            cards << card;
        }
    }
    return cards;
}

// =============================================================================
// The previews of the files of the materials
// =============================================================================

void NavigatorCoordinator::onRequestPreview(const QString& elementId) {
    if (PreviewPanel* preview = openPreview(elementId)) {
        preview->setFocus(Qt::OtherFocusReason);
    }
}

void NavigatorCoordinator::onRequestShowPage(const QString& elementId, const QString& page) {
    if (PreviewPanel* preview = openPreview(elementId)) {
        if (!preview->showPage(page)) {
            //: %1: the page the writer asked for. In Polish: W pliku nie ma strony %1
            m_statusBar->showMessage(tr("The file has no page %1").arg(page),
                                     NO_PAGE_MESSAGE_MS);
        }
        preview->setFocus(Qt::OtherFocusReason);
    }
}

QList<PreviewPanel*> NavigatorCoordinator::previews() const {
    QList<PreviewPanel*> found;
    if (m_centralTabs == nullptr) {
        return found;
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        if (auto* preview = qobject_cast<PreviewPanel*>(page)) {
            found << preview;
        }
    }
    return found;
}

PreviewPanel* NavigatorCoordinator::openPreview(const QString& elementId) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr || m_centralTabs == nullptr) {
        return nullptr;
    }
    for (PreviewPanel* preview : previews()) {
        if (preview->elementId() == elementId) {
            DocumentWindows::of(*m_centralTabs).showPage(preview);
            return preview;
        }
    }
    PreviewPanel* preview = nullptr;
    if (PdfFiles::isPdf(m_book.filePathOf(*element))) {
        // Without the preview of PDF files, the system program shows the file
        preview = PdfFiles::newPreview(m_book, elementId, m_centralTabs);
        if (preview == nullptr) {
            onRequestOpenWithSystem(elementId);
            return nullptr;
        }
    } else {
        auto* picture = new ImagePreviewPanel(m_book, elementId, m_centralTabs);
        // The card and the materials of a chapter show the picture turned as the preview does
        connect(picture, &ImagePreviewPanel::rotationChanged, m_propertiesPanel,
                &PropertiesPanel::refresh);
        preview = picture;
    }
    connect(preview, &PreviewPanel::openWithSystemRequested, this,
            &NavigatorCoordinator::onRequestOpenWithSystem);
    connect(preview, &PreviewPanel::openCardRequested, this,
            [this](const QString& id) { onRequestOpenMaterialCard(id); });
    connect(preview, &PreviewPanel::settingsRequested, this,
            &NavigatorCoordinator::sourceSettingsRequested);
    connect(preview, &PreviewPanel::newQuoteRequested, this,
            &NavigatorCoordinator::onRequestQuoteFromPreview);
    // Its bookmarks show on the cards of the material
    connect(preview, &PreviewPanel::materialChanged, this,
            &NavigatorCoordinator::onMaterialChanged);
    const int index = m_centralTabs->addTab(
        preview,
        core::ArtProvider::getInstance().getIcon(preview->property("tabIconId").toString()),
        element->title);
    m_centralTabs->setCurrentIndex(index);
    return preview;
}

} // namespace kalahari::gui
