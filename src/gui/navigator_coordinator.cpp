// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator.cpp
/// @brief Navigator panel interaction coordination implementation
///
/// OpenSpec #00038 - Phase 6: Extract Navigator Handlers from MainWindow

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_dictionary.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/chapter_document.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/file_trash.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/publishing_texts.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/spread.h"
#include "kalahari/core/text_statistics.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_types.h"
#include "kalahari/editor/statistics_collector.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/book_page_numbers.h"
#include "kalahari/gui/book_texts.h"
#include "kalahari/gui/dialogs/add_to_book_dialog.h"
#include "kalahari/gui/dialogs/delete_dialogs.h"
#include "kalahari/gui/dialogs/file_preview_dialog.h"
#include "kalahari/gui/dialogs/link_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/move_element_dialog.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/dialogs/new_quote_dialog.h"
#include "kalahari/gui/dialogs/rename_element_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/notifications.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/card_panel.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/image_preview_panel.h"
#include "kalahari/gui/panels/material_page.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/preview_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/panels/publishing_card_panel.h"
#include "kalahari/gui/panels/publishing_text_box.h"
#include "kalahari/gui/panels/spread_card.h"
#include "kalahari/gui/pdf_files.h"
#include "kalahari/gui/section_words.h"
#include "kalahari/gui/source_names.h"
#include "kalahari/gui/utils/file_location.h"
#include "kalahari/gui/widgets/relations_box.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QMetaObject>
#include <QPointer>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// How long after the last change in a chapter its words are counted for the counts of the
/// book: often enough to follow the writing, not at each key
constexpr int WORD_COUNT_DELAY_MS = 500;

/// How long a short message stays in the status bar
constexpr int STATUS_MESSAGE_MS = 2000;

/// A section of the book as the Navigator names its item, with its icon
struct SectionItem {
    const char* type;     ///< Type of the Navigator's item, e.g. "section_body"
    core::BookPlace place;
    const char* iconId;   ///< Icon of the item
};

constexpr SectionItem SECTION_ITEMS[] = {
    {"section_frontmatter", core::BookPlace::Front, "structure.frontmatter"},
    {"section_body", core::BookPlace::Main, "structure.body"},
    {"section_backmatter", core::BookPlace::Back, "structure.backmatter"},
};

/// The section whose Navigator's item has type @p type, or nullptr
const SectionItem* sectionItem(const QString& type) {
    for (const SectionItem& section : SECTION_ITEMS) {
        if (type == QLatin1String(section.type)) {
            return &section;
        }
    }
    return nullptr;
}

/// @p paths one a line, with the separators of the system; several paths are indented, as a
/// list
QString pathLines(const QStringList& paths) {
    if (paths.size() == 1) {
        return QDir::toNativeSeparators(paths.first());
    }
    QStringList lines;
    for (const QString& path : paths) {
        lines << QStringLiteral("  ") + QDir::toNativeSeparators(path);
    }
    return lines.join(QLatin1Char('\n'));
}

/// Absolute path of @p file, relative to the folder of the open project
QString projectFilePath(const core::ProjectManager& book, const QString& file) {
    return QDir::cleanPath(
        QDir(book.getProjectPath()).filePath(file));
}

/// How long the status bar says what the quick ways added
constexpr int MATERIALS_MESSAGE_MS = 6000;

/// How long the status bar says that a quote was added
constexpr int QUOTE_MESSAGE_MS = 2000;

/// How long the status bar says that a file has not the page asked for
constexpr int NO_PAGE_MESSAGE_MS = 3000;

/// How long the status bar shows what the card For Publishers says (Link to a Point and others)
constexpr int PUBLISHING_MESSAGE_MS = 4000;
/// How long a message of the card of a spread shows in the status bar
constexpr int SPREAD_MESSAGE_MS = 4000;

/// The kind of all @p kinds; none when they are of several kinds, or there are none
core::KindRef oneKindOf(const QList<core::KindRef>& kinds) {
    if (kinds.isEmpty() || std::any_of(kinds.cbegin(), kinds.cend(), [&kinds](const auto& kind) {
            return kind.kind != kinds.constFirst().kind;
        })) {
        return {};
    }
    return kinds.constFirst();
}

/// The name of @p link, an element or a section of the book, as the Navigator shows it
QString linkName(const core::ProjectManager& book, const QString& link) {
    const auto& pm = book;
    if (const core::ProjectElement* element = pm.findElement(link)) {
        return element->title;
    }
    const core::BookProject* project = pm.project();
    const std::optional<core::BookPlace> section =
        project ? project->linkedSection(link) : std::nullopt;
    return section && pm.book() ? pm.book()->sectionName(*section) : link;
}

/// The name of card @p cardId in the book's dictionary; an empty one when it has none
core::DictionaryName dictionaryNameOf(const core::ProjectManager& book, const QString& cardId) {
    const core::DictionaryName* name = book.bookDictionary().findNameOfCard(cardId);
    return name != nullptr ? *name : core::DictionaryName{};
}

/// The name @p nameId of a deleted card goes from the book's dictionary, unless the writer
/// keeps it there (@p keep)
void forgetName(core::ProjectManager& book, const QString& nameId, bool keep) {
    if (keep || nameId.isEmpty()) {
        return;
    }
    if (!book.changeBookDictionary(
            [&nameId](core::BookDictionary& dictionary) { dictionary.removeName(nameId); })) {
        core::Logger::getInstance().warn("NavigatorCoordinator: The name of a deleted card "
                                         "stays in the book's dictionary");
    }
}

/// The new material that the window of a new element chose: a copy of a file, a picture saved
/// in the Workshop's folder, a web address or none of them; of the cover, at the place of its
/// part on the cover (@p coverParts)
core::NewMaterial newMaterialOf(const dialogs::NewFileDialog& dialog,
                                const core::CoverParts& coverParts) {
    core::NewMaterial material;
    material.title = dialog.title();
    if (const QImage picture = dialog.materialPicture(); !picture.isNull()) {
        material.data = IncomingMaterials::pngOf(picture);
        material.fileName = IncomingMaterials::pictureFileName(QDateTime::currentDateTime());
    } else {
        material.filePath = dialog.materialFile();
    }
    material.url = dialog.materialAddress().toString();
    material.links = dialog.materialLinks();
    if (const QString part = dialog.coverPart(); !part.isEmpty()) {
        material.cover.part = part;
        material.cover.place = core::CoverMaterial::defaultPlaceOf(part, coverParts);
    }
    return material;
}

}  // namespace

NavigatorCoordinator::NavigatorCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                           NavigatorPanel* navigatorPanel,
                                           PropertiesPanel* propertiesPanel,
                                           QTabWidget* centralTabs, QStatusBar* statusBar,
                                           QObject* parent)
    : QObject(parent),
      m_navigatorPanel(navigatorPanel),
      m_propertiesPanel(propertiesPanel),
      m_centralTabs(centralTabs),
      m_statusBar(statusBar),
      m_wordCountTimer(new QTimer(this)),
      m_downloader(new MaterialDownloader(this)),
      m_book(book),
      m_commands(commands) {
    m_pageNumbers = new BookPageNumbers(m_book, m_commands, m_centralTabs, this);
    if (m_propertiesPanel != nullptr) {
        m_propertiesPanel->setPageNumbers(m_pageNumbers);
    }

    // The counts of the book follow the text being written, without counting at each key
    m_wordCountTimer->setSingleShot(true);
    m_wordCountTimer->setInterval(WORD_COUNT_DELAY_MS);
    connect(m_wordCountTimer, &QTimer::timeout, this, &NavigatorCoordinator::countWords);

    // The title of a page or the copy of a picture comes after the material was added
    connect(m_downloader, &MaterialDownloader::finished, this,
            &NavigatorCoordinator::onDownloadFinished);

    // New Quote from a preview works with the chapter the writer was in last
    if (m_centralTabs != nullptr) {
        connect(&DocumentWindows::of(*m_centralTabs), &DocumentWindows::frontChanged, this,
                [this](QWidget* page) {
                    if (const auto* editor = qobject_cast<EditorPanel*>(page);
                        editor != nullptr) {
                        const QString elementId = editor->property("elementId").toString();
                        if (m_book.findElement(elementId) != nullptr) {
                            m_lastChapterId = elementId;
                        }
                    }
                });
    }

    // A card under another card in its tree: the relations of the cards, or the setting of the
    // trees, which may change on another thread
    connect(&m_book, &core::ProjectManager::linksChanged, this,
            &NavigatorCoordinator::refreshCardTrees);
    m_settingsListener = core::SettingsManager::getInstance().subscribe(
        [self = QPointer<NavigatorCoordinator>(this)](const std::string& key) {
            if (self != nullptr && key == NavigatorPanel::CARDS_TREE_SETTING) {
                QMetaObject::invokeMethod(self, "refreshCardTrees", Qt::QueuedConnection);
            }
        });

    auto& logger = core::Logger::getInstance();
    logger.debug("NavigatorCoordinator created");
}

NavigatorCoordinator::~NavigatorCoordinator() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
}

bool NavigatorCoordinator::isChapterDirty(const QString& elementId) const {
    return m_dirtyChapters.value(elementId, false);
}

void NavigatorCoordinator::setChapterDirty(const QString& elementId, bool dirty) {
    m_dirtyChapters[elementId] = dirty;
}

void NavigatorCoordinator::clearDirtyChapters() {
    m_dirtyChapters.clear();
    m_uncountedChapters.clear();
}

void NavigatorCoordinator::discardChapterChanges(const QString& elementId) {
    auto& logger = core::Logger::getInstance();

    // Forget the unsaved text ProjectManager keeps (single source of truth), with its words
    // and the points of its template waiting for it, which the Properties panel shows
    m_book.discardChapterContent(elementId);

    // Clear the display cache
    m_dirtyChapters[elementId] = false;
    m_uncountedChapters.remove(elementId);

    // Clear the navigator "*" indicator
    emit chapterDirtyStateChanged(elementId, false);

    // The counts of the book are those of the file again
    m_propertiesPanel->updateWordCounts();

    logger.debug("NavigatorCoordinator: Discarded changes for chapter: {}",
                 elementId.toStdString());
}

void NavigatorCoordinator::showUnsavedText(const QString& elementId) {
    const bool unsaved = m_book.hasUnsavedText(elementId);
    if (m_dirtyChapters.value(elementId, false) != unsaved) {
        m_dirtyChapters[elementId] = unsaved;
        emit chapterDirtyStateChanged(elementId, unsaved);
        if (unsaved) {
            emit documentModified();
        }
    }
    m_propertiesPanel->updateWordCounts();
}

void NavigatorCoordinator::countWords() {
    auto& pm = m_book;
    const QSet<QString> changed = std::exchange(m_uncountedChapters, {});
    if (!pm.isProjectOpen() || changed.isEmpty()) {
        return;
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* editor = qobject_cast<EditorPanel*>(page);
        if (!editor) {
            continue;
        }
        // A chapter saved or with its changes discarded meanwhile has the words of its file
        const QString elementId = editor->property("elementId").toString();
        if (!changed.contains(elementId) || !m_dirtyChapters.value(elementId, false)) {
            continue;
        }
        // Under any rules, so that the counts of the book follow new ones at once
        if (const editor::BookEditor* bookEditor = editor->getBookEditor()) {
            pm.setEditorWords(elementId, core::WordTally::of(bookEditor->textCounts(),
                                                             bookEditor->wordCountRules()));
        }
        // The set for the publisher has a text for publishers as written
        if (const core::ProjectElement* element = pm.findElement(elementId);
            element != nullptr && core::ProjectManager::isPublishingText(*element)) {
            pm.setEditorText(elementId, editor->getContent());
        }
    }
    m_propertiesPanel->updateWordCounts();
}

EditorPanel* NavigatorCoordinator::getCurrentEditor() const {
    if (!m_centralTabs) {
        return nullptr;
    }
    // The text in front, in the book window or in a window of its own
    return qobject_cast<EditorPanel*>(DocumentWindows::of(*m_centralTabs).frontPage());
}

void NavigatorCoordinator::refreshNavigator() {
    auto& pm = m_book;
    if (const core::BookProject* project = pm.project()) {
        // Rebuilding the tree resets expansion to defaults, so keep the user's state
        const QStringList expandedIds = m_navigatorPanel->expandedItemIds();
        m_navigatorPanel->loadProject(*project, pm.bookTypes());
        m_navigatorPanel->setExpandedItemIds(expandedIds);
        // The files no element has, after the elements: it keeps whether it was open
        m_navigatorPanel->setUnassignedFiles(pm.unassignedFiles(), pm.getProjectPath());
    }
    emit refreshNavigatorRequested();
}

void NavigatorCoordinator::refreshCardTrees() {
    if (m_navigatorPanel == nullptr || !m_navigatorPanel->cardTreesChanged()) {
        return;
    }
    // The cards that stand elsewhere show there, and the current item stays
    const QHash<QString, QString> before = m_navigatorPanel->cardTrees();
    const QString current = m_navigatorPanel->currentElementId();
    refreshNavigator();
    m_navigatorPanel->showMovedCards(before);
    m_navigatorPanel->restoreCurrentElement(current);
}

void NavigatorCoordinator::refreshTabTitle(const QString& elementId) {
    const core::ProjectElement* element =
        m_book.findElement(elementId);
    if (!element) {
        return;
    }
    // The "*" dirty indicator stays
    const QString title =
        m_dirtyChapters.value(elementId, false) ? "*" + element->title : element->title;
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        // The card For Publishers keeps its name whatever version it shows
        if (page->property("elementId").toString() == elementId &&
            qobject_cast<PublishingCardPanel*>(page) == nullptr) {
            DocumentWindows::setTabText(page, title);
        }
    }
}

PublishingCardPanel* NavigatorCoordinator::openPublishingCard(const QString& elementId,
                                                              bool keys) {
    if (!m_book.isProjectOpen()) {
        m_statusBar->showMessage(tr("No book loaded"), STATUS_MESSAGE_MS);
        return nullptr;
    }
    DocumentWindows& texts = DocumentWindows::of(*m_centralTabs);
    PublishingCardPanel* card = nullptr;
    for (QWidget* page : texts.pages()) {
        if (auto* open = qobject_cast<PublishingCardPanel*>(page)) {
            card = open;
        }
    }
    if (card == nullptr) {
        card = new PublishingCardPanel(m_book, m_commands, m_centralTabs);
        const QString iconId = QStringLiteral("book.publishing");
        card->setProperty("tabIconId", iconId);
        //: The tab of the card For Publishers. In Polish: Dla wydawnictwa
        m_centralTabs->addTab(card, core::ArtProvider::getInstance().getIcon(iconId),
                              tr("For Publishers"));
        connect(card, &PublishingCardPanel::titleChanged, this,
                [this](const QString& id) { m_navigatorPanel->refreshItem(id); });
        connect(card, &PublishingCardPanel::publishingChanged, this,
                &NavigatorCoordinator::onMaterialChanged);
        connect(card, &PublishingCardPanel::requestDelete, this,
                &NavigatorCoordinator::onRequestDelete);
        connect(card, &PublishingCardPanel::requestOpen, this, [this](const QString& id) {
            if (const core::ProjectElement* element = m_book.findElement(id)) {
                onElementSelected(id, element->title);
            }
        });
        connect(card, &PublishingCardPanel::statusMessage, this, [this](const QString& text) {
            m_statusBar->showMessage(text, PUBLISHING_MESSAGE_MS);
        });
        emit publishingCardCreated(card);
    }
    texts.showPage(card);
    if (elementId.isEmpty() || !card->showVersion(elementId, keys)) {
        card->showPart(card->part(), keys);
    }
    return card;
}

void NavigatorCoordinator::refreshFirstPage(const QString& elementId) {
    // The texts after it may start on other pages too: all are placed again
    m_pageNumbers->refresh();
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* editor = qobject_cast<EditorPanel*>(page);
        if (editor && editor->property("elementId").toString() == elementId) {
            m_pageNumbers->apply(*editor, elementId);
        }
    }
}

void NavigatorCoordinator::onElementSelected(const QString& elementId, const QString& elementTitle) {
    auto& logger = core::Logger::getInstance();
    auto startTime = std::chrono::high_resolution_clock::now();
    auto logElapsed = [&](const char* step) {
        auto now = std::chrono::high_resolution_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();
        logger.info("NavigatorCoordinator::onElementSelected [{}ms] {}", ms, step);
    };

    logElapsed("START");
    logger.info("Navigator element selected: {} (id={})",
                elementTitle.toStdString(), elementId.toStdString());

    // Check if project is loaded via ProjectManager
    auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        logger.debug("No project loaded - ignoring Navigator selection");
        m_statusBar->showMessage(tr("No book loaded"), STATUS_MESSAGE_MS);
        return;
    }

    // A text for publishers is written on the card For Publishers
    if (const core::ProjectElement* text = pm.findElement(elementId);
        text != nullptr && core::ProjectManager::isPublishingText(*text)) {
        openPublishingCard(elementId, true);
        return;
    }

    // Check if this chapter is already open in a tab - if so, switch to it
    DocumentWindows& texts = DocumentWindows::of(*m_centralTabs);
    for (QWidget* page : texts.pages()) {
        if (page->property("elementId").toString() == elementId) {
            logger.debug("Chapter already open in a tab - switching to it");
            texts.showPage(page);
            m_currentElementId = elementId;
            return;
        }
    }

    // A text in the plan has no file to edit yet: its card of the Book Plan shows it
    if (const core::ProjectElement* planned = pm.findElement(elementId);
        planned != nullptr && pm.isPlannedText(*planned)) {
        emit requestShowPlanned(elementId);
        return;
    }

    // An element of a window kind opens on the tab of the module that edits it
    if (const core::ProjectElement* element = pm.findElement(elementId);
        element != nullptr && pm.formOf(*element) == core::ElementForm::Window &&
        !pm.isMaterial(*element)) {
        openWindowEditor(*element);
        return;
    }

    // Switching chapters does NOT prompt to save. The current chapter's tab stays
    // open with its "*" modified indicator (tab + navigator tree), and any unsaved
    // changes are reported once at application close. This avoids nagging on every
    // chapter switch (per the user's UX design: signal with an icon, prompt at close).

    // A text changed while it was not open and not saved yet (Replace All in Book): the tab
    // has its file as the saved text and the change as an edit, to save or to undo
    const bool unsaved = pm.hasUnsavedText(elementId);
    const QString unsavedText = unsaved ? pm.chapterText(elementId) : QString();

    // Load chapter content from file via ProjectManager
    logElapsed("Before loadChapterContent");
    QString content = pm.loadChapterContent(elementId);
    logElapsed("After loadChapterContent");

    if (content.isEmpty()) {
        logger.warn("Failed to load content for element: {}", elementId.toStdString());
        // Still create tab but with empty content
    }

    // Create new editor tab with the element's icon, as in the navigator; a character, a
    // location or an item has its full card, with its text beside its data
    logElapsed("Before new EditorPanel");
    const core::ProjectElement* element = pm.findElement(elementId);
    EditorPanel* newEditor = createEditorPanel(element, elementId);
    logElapsed("After new EditorPanel");
    // A chapter of a book open read-only is read, copied and searched only; before the tab
    // comes, as the commands follow the tab in front
    newEditor->getBookEditor()->setReadOnly(pm.isReadOnly());
    // The margins and the numbers of its pages: its first page in the book
    m_pageNumbers->apply(*newEditor, elementId);
    // A kind the program does not have: its icon on the book's card of its package
    const core::PackageCard* card =
        element != nullptr && element->hasKind() && !pm.kindOf(*element)
            ? pm.packageCard(element->kind.packageId)
            : nullptr;
    const QString iconId = element ? NavigatorPanel::iconIdOf(pm.bookTypes(), *element, card)
                                   : QStringLiteral("template.chapter");
    QIcon chapterIcon = core::ArtProvider::getInstance().getPackageIcon(iconId, card);
    // Store element ID for save operations, before the tab comes: the tab in front decides
    // what Save and Save As do
    newEditor->setProperty("elementId", elementId);
    int tabIndex = m_centralTabs->addTab(newEditor, chapterIcon, elementTitle);
    newEditor->setProperty("tabIconId", iconId);
    if (card != nullptr) {
        newEditor->setProperty("tabIconPackage", card->id);  // refreshTabIcons()
    }
    m_centralTabs->setCurrentIndex(tabIndex);
    m_currentElementId = elementId;

    // The text loaded is the saved text (BookEditor::fromKml()); the signals below are
    // connected after it, so loading counts no words
    // The images of the text name their files in the book's main folder
    newEditor->setImagesFolder(pm.imagesBaseFolder());
    logElapsed("Before setContent");
    const bool complete = newEditor->setContent(content);
    logElapsed("After setContent");

    // The tab and the Navigator show a "*" while the text differs from the saved text: a
    // letter typed and deleted again, or an edit undone, leaves none
    connect(newEditor, &EditorPanel::modifiedChanged, this,
            [this, elementId, newEditor](bool modified) {
                showChapterModified(elementId, newEditor, modified);
            });
    // The words of the book follow the text, before it is saved
    connect(newEditor, &EditorPanel::contentChanged, this, [this, elementId]() {
        if (m_book.isProjectOpen()) {
            m_uncountedChapters.insert(elementId);
            m_wordCountTimer->start();
        }
    });
    // Replace All can be undone in the editor only until the chapter is closed: the book
    // keeps the text before it as a version
    const editor::BookEditor* bookEditor = newEditor->getBookEditor();
    connect(bookEditor, &editor::BookEditor::aboutToReplaceAll, this,
            [this, elementId, bookEditor](const QString& found, const QString& replacement,
                                          int count) {
                keepVersionBeforeReplaceAll(m_book, elementId, bookEditor->toKml(), found,
                                            replacement, count);
            });

    // The change not saved, as an edit of the tab: it shows the "*" of a text to save
    if (unsaved) {
        m_dirtyChapters[elementId] = false;
        newEditor->getBookEditor()->replaceWithKml(unsavedText);
    }

    // Connect to statistics collector if available (OpenSpec #00042 Task 7.7)
    if (m_statisticsCollector) {
        newEditor->setStatisticsCollector(m_statisticsCollector);
        logger.debug("NavigatorCoordinator: EditorPanel connected to StatisticsCollector");
    }

    // Update PropertiesPanel to show chapter properties
    m_propertiesPanel->showChapterProperties(elementId);

    emit elementOpened(elementId);

    logger.info("Opened chapter: {} ({})", elementTitle.toStdString(), elementId.toStdString());
    m_statusBar->showMessage(tr("Opened: %1").arg(elementTitle), 2000);

    if (!complete) {
        const core::KindWords kind = element ? wordsOf(m_book, *element) : mainWords(m_book);
        EditorPanel::warnDamagedChapter(m_centralTabs->window(), elementTitle, &kind);
    }
}

void NavigatorCoordinator::openWindowEditor(const core::ProjectElement& element) {
    // A spread has the card of the program
    if (m_book.isSpread(element)) {
        openSpreadCard(element);
        return;
    }
    const core::KindRef kind = m_book.kindOf(element);
    const std::shared_ptr<core::IWindowEditorProvider> provider =
        kind ? core::windowEditorProvider(kind.kind->editor) : nullptr;
    if (!provider) {
        core::Logger::getInstance().warn("NavigatorCoordinator: No editor of {} for {}",
                                         kind ? kind.kind->editor.toStdString() : std::string(),
                                         element.id.toStdString());
        //: The status bar, when an element of the Workshop has no editor in the program. In
        //: Polish: Program nie ma jeszcze edytora {kind:genitive}.
        m_statusBar->showMessage(
            core::fillWords(tr("The program does not have an editor for the {kind} yet."),
                            {{QStringLiteral("kind"), wordsOf(m_book, element)}}),
            5000);
        return;
    }
    const QString elementId = element.id;
    QWidget* page =
        provider->createEditor(windowEditorContext(provider->editorId(), elementId), m_centralTabs);
    if (page == nullptr) {
        return;
    }
    const QString iconId = NavigatorPanel::iconIdOf(m_book.bookTypes(), element, nullptr);
    page->setProperty("elementId", elementId);
    page->setProperty("tabIconId", iconId);
    const int index = m_centralTabs->addTab(
        page, core::ArtProvider::getInstance().getIcon(iconId), element.title);
    m_centralTabs->setCurrentIndex(index);
    page->setFocus(Qt::OtherFocusReason);
    m_currentElementId = elementId;
    m_statusBar->showMessage(tr("Opened: %1").arg(element.title), STATUS_MESSAGE_MS);
}

void NavigatorCoordinator::openSpreadCard(const core::ProjectElement& element) {
    auto* card = new SpreadCard(m_book, m_pageNumbers, element.id, m_centralTabs);
    const QString iconId = NavigatorPanel::iconIdOf(m_book.bookTypes(), element, nullptr);
    card->setProperty("tabIconId", iconId);
    connect(card, &SpreadCard::moveRequested, this, &NavigatorCoordinator::onRequestMove);
    connect(card, &SpreadCard::materialAdded, this, &NavigatorCoordinator::refreshNavigator);
    connect(card, &SpreadCard::statusMessage, this, [this](const QString& text) {
        m_statusBar->showMessage(text, SPREAD_MESSAGE_MS);
    });
    emit spreadCardCreated(card);
    const int index = m_centralTabs->addTab(
        card, core::ArtProvider::getInstance().getIcon(iconId), element.title);
    m_centralTabs->setCurrentIndex(index);
    if (SpreadPagesView* pages = card->view()) {
        pages->setFocus(Qt::OtherFocusReason);
    }
    m_currentElementId = element.id;
    m_statusBar->showMessage(tr("Opened: %1").arg(element.title), STATUS_MESSAGE_MS);
}

core::WindowEditorContext NavigatorCoordinator::windowEditorContext(const QString& editorId,
                                                                    const QString& elementId) {
    return core::WindowEditorContext{
        .book=m_book, .commands=m_commands, .elementId=elementId,
        .openSettings=[this, editorId]() { emit windowEditorSettingsRequested(editorId); },
        .openElement=[this](const QString& otherId) { onRequestOpenLink(otherId); }};
}

void NavigatorCoordinator::offerAfterRelation(RelationsBox* box, const QString& cardId,
                                              const QString& otherId,
                                              const QString& relationId) {
    if (box == nullptr) {
        return;
    }
    for (const std::shared_ptr<core::IWindowEditorProvider>& provider :
         core::windowEditorProviders()) {
        if (QWidget* offer = provider->relationAdded(
                windowEditorContext(provider->editorId(), QString()), cardId, otherId,
                relationId, box)) {
            box->showOffer(offer);
            return;
        }
    }
}

void NavigatorCoordinator::runWindowEditorCommand(const std::string& commandId) {
    for (const std::shared_ptr<core::IWindowEditorProvider>& provider :
         core::windowEditorProviders()) {
        for (const core::WindowEditorCommand& command : provider->commands()) {
            if (command.id == commandId && command.run) {
                command.run(windowEditorContext(provider->editorId(), QString()),
                            m_centralTabs->window());
                return;
            }
        }
    }
}

EditorPanel* NavigatorCoordinator::createEditorPanel(const core::ProjectElement* element,
                                                     const QString& elementId) {
    if (element != nullptr && m_book.isCard(*element)) {
        return createCardPanel(elementId);
    }
    return new EditorPanel(m_book, m_commands, m_centralTabs);
}

CardPanel* NavigatorCoordinator::createCardPanel(const QString& elementId) {
    auto* panel = new CardPanel(m_book, m_commands, elementId, m_centralTabs);
    const CardPage* page = panel->page();
    // A new name on the card: its tab, the Navigator and the short card show it
    connect(page, &CardPage::titleChanged, this, [this](const QString& cardId) {
        refreshTabTitle(cardId);
        m_navigatorPanel->refreshItem(cardId);
    });
    // A portrait from a file is a new material of the Workshop, as is a card made with a
    // relation
    connect(page, &CardPage::materialAdded, this, &NavigatorCoordinator::refreshNavigator);
    connect(page, &CardPage::cardAdded, this, &NavigatorCoordinator::refreshNavigator);
    connect(page, &CardPage::relationAdded, this, &NavigatorCoordinator::offerAfterRelation);
    connect(page, &CardPage::requestSettings, this,
            &NavigatorCoordinator::cardSettingsRequested);
    // The other card of a relation: its full card; a chapter of the card in its editor
    const auto open = [this](const QString& otherId) {
        if (const core::ProjectElement* element = m_book.findElement(otherId)) {
            onElementSelected(otherId, element->title);
        }
    };
    connect(page, &CardPage::requestOpenCard, this, open);
    connect(page, &CardPage::requestOpenChapter, this, open);
    connect(page, &CardPage::requestOpenMaterial, this,
            &NavigatorCoordinator::onRequestOpenMaterial);
    // What is dropped on the card: its materials
    connect(page, &CardPage::requestAddMaterials, this,
            &NavigatorCoordinator::onRequestAddMaterials);
    connect(page, &CardPage::requestFindInBook, this,
            &NavigatorCoordinator::findInBookRequested);
    // The declension of its name: the window "Name", another name
    connect(page, &CardPage::requestNameWindow, this,
            &NavigatorCoordinator::nameWindowRequested);
    connect(page, &CardPage::requestOtherName, this, [this, page](const QString& cardId) {
        emit otherNameRequested(cardId, page->window());
    });
    return panel;
}

void NavigatorCoordinator::onRequestRename(const QString& elementId, const QString& currentTitle) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Rename requested but no project open");
        return;
    }

    Q_UNUSED(currentTitle);  // display text is decorated; the clean title comes from the model

    // Resolve the target and read its REAL title from the model. The passed-in
    // currentTitle is the tree item's DISPLAY text, which carries decorations (the
    // "*" dirty indicator and a " [Status]" suffix); using it would leak those into
    // the renamed title (e.g. a doubled "[Draft]").
    const core::ProjectElement* element = pm.findElement(elementId);
    if (!element) {
        logger.warn("NavigatorCoordinator: Element not found for rename: {}",
                    elementId.toStdString());
        return;
    }
    const QString cleanTitle = element->title;

    // Ask for the new name (it starts as the clean title)
    dialogs::RenameElementDialog dialog(cleanTitle,
                                        NavigatorPanel::iconIdOf(pm.bookTypes(), *element),
                                        qobject_cast<QWidget*>(parent()));
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QString newTitle = dialog.name();
    if (newTitle.isEmpty() || newTitle == cleanTitle) {
        return;  // No change
    }

    // ProjectManager saves the project at once
    if (!pm.renameElement(elementId, newTitle)) {
        logger.error("NavigatorCoordinator: Failed to save the project after rename");
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), tr("Rename Failed"),
                                        tr("Failed to save changes."));
        return;
    }
    logger.info("NavigatorCoordinator: Renamed element '{}' to '{}'",
                elementId.toStdString(), newTitle.toStdString());

    // Refresh navigator and the open tab to show new name; in the Workshop the element goes
    // to the place of its new title
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    refreshTabTitle(elementId);

    m_statusBar->showMessage(tr("Renamed to '%1'").arg(newTitle), 2000);
    emit documentModified();
}

void NavigatorCoordinator::onRequestDelete(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Delete requested but no project open");
        return;
    }

    const core::ProjectElement* found = pm.findElement(elementId);
    if (!found) {
        logger.warn("NavigatorCoordinator: Element not found for delete: {}", elementId.toStdString());
        dialogs::MessageDialog::warning(window, tr("Delete Failed"),
                                        tr("Could not find the element to delete."));
        return;
    }
    // A copy: deleting it changes the project
    const core::ProjectElement element = *found;

    // The window lists what goes from the book and says where the files go: they stay in the
    // book's folder, or go to the system's Trash, or for good from a folder without one
    dialogs::DeleteFromBookDialog::Content content;
    content.element = element;
    content.files = pm.filesOf(element);
    content.projectFolder = pm.getProjectPath();
    content.trash = !content.files.isEmpty() &&
                    std::all_of(content.files.cbegin(), content.files.cend(),
                                [](const QString& file) { return core::canMoveToTrash(file); });
    content.unassigned =
        std::all_of(content.files.cbegin(), content.files.cend(),
                    [&pm](const QString& file) { return pm.listsAsUnassigned(file); });
    // A card's name in the book's dictionary goes with it, unless the writer keeps it there
    const core::DictionaryName cardName = dictionaryNameOf(pm, elementId);
    content.dictionaryName = cardName.text();
    dialogs::DeleteFromBookDialog dialog(content, pm.bookTypes(), window);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const bool withFiles = dialog.deleteFiles();

    // The files that stay, or go to the Trash, keep the changes of the open tabs
    if (!withFiles || content.trash) {
        const QList<const core::ProjectElement*> unsaved = saveTextsOf(element);
        if (!unsaved.isEmpty()) {
            QString question;
            if (unsaved.size() == 1) {
                const QHash<QString, core::KindWords> nouns{
                    {QStringLiteral("kind"), wordsOf(m_book, *unsaved.first())}};
                //: In Polish: Zmian w {kind:locative} „%1” nie udało się zapisać w pliku.
                //: Mimo to usunąć {kind:m=go|f=ją|n=je|p=je} z książki? Plik zachowa tekst
                //: zapisany wcześniej.
                question = core::fillWords(tr("The changes in the {kind} \"%1\" could not be "
                                              "saved to its file.\n\nDelete {kind:s=it|p=them} "
                                              "from the book anyway? The file keeps the text "
                                              "saved before."),
                                           nouns)
                               .arg(unsaved.first()->title);
            } else {
                QStringList titles;
                for (const core::ProjectElement* each : unsaved) {
                    titles << QStringLiteral("  ") + each->title;
                }
                question = tr("The changes in these elements could not be saved to their "
                              "files:\n%1\n\nDelete them from the book anyway? Their files keep "
                              "the text saved before.")
                               .arg(titles.join(QLatin1Char('\n')));
            }
            if (!dialogs::MessageDialog::confirm(window, tr("Delete from Book"), question,
                                                 tr("Delete &Anyway"),
                                                 dialogs::MessageDialog::Kind::Warning,
                                                 dialogs::MessageDialog::DefaultButton::Cancel)) {
                return;
            }
        }
    }

    // ProjectManager takes the element, with the elements inside it, out of the project and
    // saves it at once
    const std::optional<core::ProjectElement> removed = pm.removeElement(elementId);
    if (!removed) {
        logger.error("NavigatorCoordinator: Failed to save the project after delete");
        dialogs::MessageDialog::warning(window, tr("Delete Failed"),
                                        tr("Failed to save changes."));
        return;
    }
    logger.info("NavigatorCoordinator: Deleted element: {}", elementId.toStdString());
    forgetName(pm, cardName.id, dialog.keepName());
    closeTabsOf(*removed);

    // The files go to the Trash, or for good from a folder without one; those that stay are
    // under "Unassigned Files"
    if (withFiles) {
        deleteFiles(content.files, content.trash);
    }
    refreshNavigator();
    m_propertiesPanel->refresh();  // a deleted element leaves the panel to the book

    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(m_book, element)}};
    //: In Polish: Usunięto {kind:accusative} z książki: %1
    m_statusBar->showMessage(
        core::fillWords(tr("{Kind} deleted from the book: %1"), nouns).arg(element.title), 2000);
    emit documentModified();
}

QList<const core::ProjectElement*> NavigatorCoordinator::saveTextsOf(
    const core::ProjectElement& element) {
    auto& pm = m_book;
    QList<const core::ProjectElement*> unsaved;

    // A text with a file gets the changes of its open tab; a part or a window element has no
    // text
    if (pm.formOf(element) == core::ElementForm::Text && !element.file.isEmpty()) {
        EditorPanel* editor = nullptr;
        for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
            auto* tab = qobject_cast<EditorPanel*>(page);
            if (tab && tab->property("elementId").toString() == element.id) {
                editor = tab;
                break;
            }
        }
        const bool changed = editor && editor->isModified();  // than the saved text
        if (changed) {
            pm.setChapterContent(element.id, editor->getContent());
        }
        // Also a text not open, changed and not saved yet (Replace All in Book)
        const bool toSave = changed || pm.hasUnsavedText(element.id);
        if (!pm.saveChapterContent(element.id)) {
            unsaved.append(&element);
        } else if (toSave) {
            // Saved: the tab and the Navigator no longer show changes
            m_dirtyChapters[element.id] = false;
            emit chapterDirtyStateChanged(element.id, false);
            if (changed) {
                editor->setUnmodified();
                const QString tabText = DocumentWindows::tabText(editor);
                if (tabText.startsWith(QLatin1Char('*'))) {
                    DocumentWindows::setTabText(editor, tabText.mid(1));
                }
            }
        }
        // The file goes back to the book with its title, status and notes: a book made before
        // Kalahari wrote them to the files has others there
        if (!unsaved.contains(&element) && !pm.saveChapterDetails(element.id)) {
            core::Logger::getInstance().warn("NavigatorCoordinator: The file of '{}' keeps "
                                             "the title, the status and the notes it had",
                                             element.title.toStdString());
        }
    }
    for (const core::ProjectElement& inner : element.elements) {
        unsaved.append(saveTextsOf(inner));
    }
    return unsaved;
}

QStringList NavigatorCoordinator::deleteFiles(const QStringList& files, bool trash,
                                             bool* forGood) {
    auto& logger = core::Logger::getInstance();
    auto* window = qobject_cast<QWidget*>(parent());
    bool gone = false;
    QStringList refused;
    QStringList failed;
    QStringList trashed;
    QStringList deletedForGood;
    for (const QString& file : files) {
        if (trash) {
            if (core::moveToTrash(file)) {
                trashed << file;
            } else {
                refused << file;
            }
        } else if (QFile::remove(file)) {
            gone = true;
            deletedForGood << file;
        } else {
            failed << file;
        }
    }

    // What the Trash did not take goes for good only when the writer says so
    QStringList kept;
    if (!refused.isEmpty()) {
        const bool one = refused.size() == 1;
        const QHash<QString, core::KindWords> nouns{
            {QStringLiteral("bin"), dialogs::trashWords()}};
        const QString question =
            core::fillWords(one ? tr("The {bin} did not take the file:\n%1\n\nDelete it for "
                                     "good? It cannot be restored then.")
                                : tr("The {bin} did not take these files:\n%1\n\nDelete them "
                                     "for good? They cannot be restored then."),
                            nouns)
                .arg(pathLines(refused));
        dialogs::MessageDialog dialog(dialogs::MessageDialog::Kind::Warning,
                                      one ? tr("Delete File") : tr("Delete Files"), question,
                                      window);
        dialog.setQuestionButtons(tr("Delete for &Good"),
                                  one ? tr("&Keep the File") : tr("&Keep the Files"));
        dialog.setDefaultButton(dialogs::MessageDialog::DefaultButton::Cancel);
        dialog.exec();
        if (dialog.answer() == dialogs::MessageDialog::Answer::Accept) {
            for (const QString& file : std::as_const(refused)) {
                if (QFile::remove(file)) {
                    gone = true;
                    deletedForGood << file;
                } else {
                    failed << file;
                }
            }
        } else {
            kept << refused;
        }
    }

    // The versions of the texts go as their files went; those of a file that stays stay
    auto& pm = m_book;
    const QStringList versionsStay =
        pm.deleteVersionsOf(trashed, true) + pm.deleteVersionsOf(deletedForGood, false);
    if (!versionsStay.isEmpty()) {
        logger.warn("NavigatorCoordinator: The versions of {} deleted file(s) stay",
                    versionsStay.size());
    }

    if (!failed.isEmpty()) {
        logger.error("NavigatorCoordinator: Could not delete {} file(s)", failed.size());
        const bool one = failed.size() == 1;
        dialogs::MessageDialog::error(window, one ? tr("Delete File") : tr("Delete Files"),
                                      (one ? tr("The file could not be deleted:\n%1")
                                           : tr("These files could not be deleted:\n%1"))
                                          .arg(pathLines(failed)));
        kept << failed;
    }
    if (forGood) {
        *forGood = gone;
    }
    logger.info("NavigatorCoordinator: Deleted {} of {} file(s){}", files.size() - kept.size(),
                files.size(), trash ? " to the Trash" : "");
    return kept;
}

void NavigatorCoordinator::onRequestPreviewUnassigned(const QString& file) {
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());
    if (!pm.isProjectOpen()) {
        return;
    }

    const QString path = projectFilePath(m_book, file);
    const std::optional<core::ChapterDocument> chapter = core::ChapterDocument::load(path);
    if (!chapter) {
        dialogs::MessageDialog::warning(
            window, tr("Preview"),
            tr("The file could not be read:\n%1").arg(QDir::toNativeSeparators(path)));
        refreshNavigator();  // The Navigator shows the files there are
        return;
    }
    dialogs::FilePreviewDialog dialog(*chapter, path, pm.getProjectPath(), window);
    dialog.exec();
    switch (dialog.choice()) {
    case dialogs::FilePreviewDialog::Choice::AddToBook:
        onRequestAddUnassigned(file);
        break;
    case dialogs::FilePreviewDialog::Choice::Delete:
        onRequestDeleteUnassigned(file);
        break;
    case dialogs::FilePreviewDialog::Choice::Close:
        break;
    }
}

void NavigatorCoordinator::onRequestAddUnassigned(const QString& file) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());
    if (!pm.isProjectOpen()) {
        return;
    }

    // The element takes the title, the status and the notes of the file
    const QString path = projectFilePath(m_book, file);
    const std::optional<core::ChapterDocument> chapter = core::ChapterDocument::load(path);
    if (!chapter) {
        dialogs::MessageDialog::warning(
            window, tr("Add to Book"),
            tr("The file could not be read:\n%1").arg(QDir::toNativeSeparators(path)));
        refreshNavigator();
        return;
    }
    const dialogs::AddToBookDialog::Book book = dialogs::AddToBookDialog::openBook(m_book, path);
    if (book.choices.isEmpty()) {
        dialogs::MessageDialog::warning(window, tr("Add to Book"),
                                        tr("No element of this book can have a text."));
        return;
    }
    dialogs::AddToBookDialog dialog({path, chapter->title(), chapter->status(), true}, book,
                                    pm.bookTypes(), window);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const core::ElementPlace at = dialog.place();
    const QString title = dialog.title();
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(dialog.kind())}};
    const QString elementId =
        pm.addUnassignedFile(file, dialog.kind(), title, at.place, at.groupId, at.index);
    if (elementId.isEmpty()) {
        logger.error("NavigatorCoordinator: Failed to add '{}' to the book", file.toStdString());
        //: In Polish: Nie udało się dodać {kind:genitive}
        dialogs::MessageDialog::warning(window, core::fillWords(tr("Add {Kind} Failed"), nouns),
                                        tr("The file could not be added to the book. The "
                                           "program's log has the details."));
        refreshNavigator();
        return;
    }
    logger.info("NavigatorCoordinator: Added '{}' to the book as '{}' (id={})",
                file.toStdString(), title.toStdString(), elementId.toStdString());

    // The new element is shown, also inside a collapsed part
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    //: In Polish: Dodano {kind:accusative} do książki: %1
    m_statusBar->showMessage(
        core::fillWords(tr("{Kind} added to the book: %1"), nouns).arg(title), STATUS_MESSAGE_MS);
    emit documentModified();
}

void NavigatorCoordinator::onRequestDeleteUnassigned(const QString& file) {
    auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        return;
    }
    QList<core::UnassignedFile> files = pm.unassignedFiles();
    files.removeIf([&file](const core::UnassignedFile& each) { return each.file != file; });
    deleteUnassigned(files);
}

void NavigatorCoordinator::onRequestDeleteAllUnassigned() {
    auto& pm = m_book;
    if (pm.isProjectOpen()) {
        deleteUnassigned(pm.unassignedFiles());
    }
}

void NavigatorCoordinator::deleteUnassigned(const QList<core::UnassignedFile>& files) {
    // Files that are gone already: the Navigator shows the files there are
    if (files.isEmpty()) {
        refreshNavigator();
        return;
    }

    auto& pm = m_book;
    QStringList paths;
    for (const core::UnassignedFile& file : files) {
        paths << projectFilePath(m_book, file.file);
    }
    const bool trash = std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
        return core::canMoveToTrash(path);
    });
    dialogs::DeleteFilesDialog dialog(files, pm.getProjectPath(), trash,
                                      qobject_cast<QWidget*>(parent()));
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    bool forGood = false;
    const QStringList kept = deleteFiles(paths, trash, &forGood);
    refreshNavigator();

    // What happened to them, as the window said it would
    const qsizetype deleted = paths.size() - kept.size();
    if (deleted > 0) {
        const bool inTrash = trash && !forGood;
        const QHash<QString, core::KindWords> nouns{
            {QStringLiteral("bin"), dialogs::trashWords()}};
        QString message;
        if (paths.size() == 1) {
            //: In Polish: Przeniesiono plik do Kosza: %1
            message = inTrash ? core::fillWords(tr("File moved to the {bin}: %1"), nouns)
                              : tr("File deleted: %1");
            message = message.arg(QFileInfo(paths.first()).fileName());
        } else {
            //: In Polish: Przeniesiono pliki do Kosza: %1
            message = inTrash ? core::fillWords(tr("Files moved to the {bin}: %1"), nouns)
                              : tr("Files deleted: %1");
            message = message.arg(deleted);
        }
        m_statusBar->showMessage(message, 2000);
    }
}

void NavigatorCoordinator::closeTabsOf(const core::ProjectElement& element) {
    const QList<QWidget*> pages = DocumentWindows::of(*m_centralTabs).pages();
    for (auto it = pages.crbegin(); it != pages.crend(); ++it) {
        QWidget* widget = *it;
        if (widget->property("elementId").toString() == element.id &&
            qobject_cast<PublishingCardPanel*>(widget) != nullptr) {
            // The card For Publishers stays: it shows another version of the part
            widget->setProperty("elementId", QString());
            continue;
        }
        if (widget->property("elementId").toString() == element.id) {
            DocumentWindows::removePage(widget);
            widget->deleteLater();
        }
    }

    // Its unsaved changes went with it
    if (m_dirtyChapters.take(element.id)) {
        emit chapterDirtyStateChanged(element.id, false);
    }
    if (m_currentElementId == element.id) {
        m_currentElementId.clear();
    }

    for (const core::ProjectElement& inner : element.elements) {
        closeTabsOf(inner);
    }
}

void NavigatorCoordinator::showChapterModified(const QString& elementId, EditorPanel* editor,
                                              bool modified) {
    if (!m_book.isProjectOpen()
        || modified == m_dirtyChapters.value(elementId, false)) {
        return;  // shown already, e.g. by the save that made the text the saved text
    }
    const bool inTabs = DocumentWindows::tabsOf(editor) != nullptr;
    const QString tabText = DocumentWindows::tabText(editor);
    if (modified) {
        // Only the text of the chapter changed, not the book (.klh): its structure and data are
        // saved at once
        m_dirtyChapters[elementId] = true;
        if (inTabs && !tabText.startsWith(QLatin1Char('*'))) {
            DocumentWindows::setTabText(editor, QLatin1Char('*') + tabText);
        }
        emit chapterDirtyStateChanged(elementId, true);
        emit documentModified();
    } else {
        // Back to the saved text: nothing to save, and the words are those of its file. The
        // points of a template ticked off meanwhile are those of the saved text.
        m_book.saveWaitingPoints(elementId);
        discardChapterChanges(elementId);
        if (tabText.startsWith(QLatin1Char('*'))) {
            DocumentWindows::setTabText(editor, tabText.mid(1));
        }
    }
}

void NavigatorCoordinator::onRequestMove(const QString& elementId, int direction) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    core::BookProject* project = pm.project();
    if (!project) {
        logger.warn("NavigatorCoordinator: Move requested but no project open");
        return;
    }

    // An element moves within its list: a section of the book or a part
    qsizetype index = -1;
    const QList<core::ProjectElement>* list = project->listOf(elementId, &index);
    if (!list) {
        logger.warn("NavigatorCoordinator: Element not found for move: {}",
                    elementId.toStdString());
        return;
    }
    const qsizetype newIndex = index + direction;
    if (newIndex < 0 || newIndex >= list->size()) {
        logger.debug("NavigatorCoordinator: Could not move element: {} (at boundary)",
                     elementId.toStdString());
        return;
    }

    // ProjectManager saves the project at once
    if (!pm.moveElement(elementId, newIndex)) {
        logger.error("NavigatorCoordinator: Failed to save the project after move");
        return;
    }
    logger.info("NavigatorCoordinator: Moved element {} from {} to {}",
                elementId.toStdString(), index, newIndex);

    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    m_statusBar->showMessage(direction < 0 ? tr("Moved up") : tr("Moved down"), 2000);
    emit documentModified();
}

void NavigatorCoordinator::onRequestProperties(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Properties requested but no project open");
        return;
    }

    if (elementId.isEmpty() || elementId == "document") {
        // Show project properties
        logger.debug("NavigatorCoordinator: Showing project properties");
        m_propertiesPanel->showProjectProperties();
    } else {
        // Show element properties
        logger.debug("NavigatorCoordinator: Showing properties for element: {}", elementId.toStdString());
        m_propertiesPanel->showChapterProperties(elementId);
    }
}

void NavigatorCoordinator::onRequestEndpaperProperties(const QString& side) {
    if (m_book.isProjectOpen()) {
        m_propertiesPanel->showEndpaperProperties(side);
    }
}

void NavigatorCoordinator::onRequestSectionProperties(const QString& sectionType) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Section properties requested but no project open");
        return;
    }

    logger.debug("NavigatorCoordinator: Showing section properties: {}", sectionType.toStdString());
    m_propertiesPanel->showSectionProperties(sectionType);
}

void NavigatorCoordinator::onRequestPartProperties(const QString& partId) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Part properties requested but no project open");
        return;
    }

    logger.debug("NavigatorCoordinator: Showing part properties: {}", partId.toStdString());
    m_propertiesPanel->showPartProperties(partId);
}

void NavigatorCoordinator::onElementMoved(const QString& elementId, int index) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    // ProjectManager saves the project at once
    if (pm.moveElement(elementId, index)) {
        logger.info("NavigatorCoordinator: Moved element {} to place {}",
                    elementId.toStdString(), index);
        emit documentModified();
    } else {
        logger.error("NavigatorCoordinator: Failed to move element {}", elementId.toStdString());
    }

    // The tree shows the order of the project, also when the move failed
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
}

void NavigatorCoordinator::onRequestMoveTo(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Move requested but no project open");
        return;
    }

    const dialogs::MoveElementDialog::Book book =
        dialogs::MoveElementDialog::openBook(m_book, elementId);
    if (book.sections.isEmpty()) {
        logger.warn("NavigatorCoordinator: Element not found for move: {}",
                    elementId.toStdString());
        refreshNavigator();
        return;
    }
    dialogs::MoveElementDialog dialog(book, pm.bookTypes(), qobject_cast<QWidget*>(parent()));
    if (dialog.exec() == QDialog::Accepted && dialog.movesElement()) {
        moveElementTo(elementId, dialog.place(), dialog.volume());
    }
}

void NavigatorCoordinator::onElementMovedTo(const QString& elementId,
                                            const core::ElementPlace& place,
                                            const QString& bookId) {
    moveElementTo(elementId, place, bookId);
}

void NavigatorCoordinator::moveElementTo(const QString& elementId,
                                         const core::ElementPlace& place,
                                         const QString& bookId) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    const core::ProjectElement* element = pm.findElement(elementId);
    if (!element) {
        logger.warn("NavigatorCoordinator: Element not found for move: {}",
                    elementId.toStdString());
        refreshNavigator();
        return;
    }
    const QString title = element->title;
    const QHash<QString, core::KindWords> nouns{
        {QStringLiteral("kind"), wordsOf(m_book, *element)}};

    // ProjectManager saves the project at once
    if (!pm.moveElementTo(elementId, place, bookId)) {
        logger.error("NavigatorCoordinator: Failed to move element {}", elementId.toStdString());
        refreshNavigator();
        //: In Polish: Nie udało się przenieść {kind:genitive}
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()),
                                        core::fillWords(tr("Move {Kind} Failed"), nouns),
                                        tr("The changes in the book could not be saved. The "
                                           "program's log has the details."));
        return;
    }

    // The element is shown at its new place, also inside a collapsed part
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    m_propertiesPanel->refresh();
    //: %1: the title of the element. In Polish: Przeniesiono {kind:accusative}: %1
    m_statusBar->showMessage(core::fillWords(tr("{Kind} moved: %1"), nouns).arg(title), STATUS_MESSAGE_MS);
    emit documentModified();
}


// =============================================================================
// Add Element
// =============================================================================

void NavigatorCoordinator::onRequestAdd(const AddTarget& target) {
    addWithWindow(target);
}

bool NavigatorCoordinator::onRequestAddCard(const QString& title, const core::KindRef& kind) {
    AddTarget target;
    target.scope = AddTarget::Scope::Workshop;
    target.kind = kind;
    target.byName = true;
    return addWithWindow(target, {}, title);
}

bool NavigatorCoordinator::addWithWindow(
    const AddTarget& target, const std::function<void(dialogs::NewFileDialog&)>& prepare,
    const QString& title) {
    auto& logger = core::Logger::getInstance();
    if (!m_book.isProjectOpen() || m_book.isReadOnly()) {
        logger.warn("NavigatorCoordinator: Add requested but no book can be changed");
        return false;
    }

    // The window starts at the place it was opened on; without a choice at its top it offers
    // the kinds of that place only
    const dialogs::NewFileDialog::Book book =
        dialogs::NewFileDialog::forAdding(m_book, target, NavigatorPanel::addChooser());
    if (book.kinds.isEmpty()) {
        logger.warn("NavigatorCoordinator: Nothing can be added there");
        return false;
    }

    // A card chosen by its name needs no window: it is added at once, with the name given or
    // the proposed one ("Character 3"), and its form opens with the name selected
    if (book.byName && book.kinds.at(book.current).kind.kind->isCard()) {
        return addCardByName(book.kinds.at(book.current), title);
    }

    dialogs::NewFileDialog dialog(book, m_book.bookTypes(), qobject_cast<QWidget*>(parent()));
    if (!title.isEmpty()) {
        dialog.setTitle(title);
    }
    if (prepare) {
        prepare(dialog);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    return addChosen(dialog);
}

bool NavigatorCoordinator::addCardByName(const dialogs::NewFileKind& entry,
                                         const QString& title) {
    const QString name = title.simplified().isEmpty() ? entry.title : title.simplified();
    const QString elementId = m_book.addElement(entry.kind, name, entry.place.place,
                                                entry.place.groupId, entry.place.index);
    if (!showAddedOrWhy(elementId, entry.kind, name)) {
        return false;
    }
    emit documentModified();
    return true;
}

bool NavigatorCoordinator::addChosen(const dialogs::NewFileDialog& dialog) {
    const core::KindRef kind = dialog.kind();
    const QString chosenTitle = dialog.title();
    // A material is a copy of a file in the Workshop's folder, a picture saved there, a web
    // address or none of them; any other element gets its chapter file, and ProjectManager
    // saves the project at once
    const bool material = kind && kind.kind->isMaterial();
    const QString elementId =
        material ? m_book.addMaterial(newMaterialOf(dialog, m_book.coverParts()), kind)
                 : addTextChosen(dialog, kind, chosenTitle);
    const QString why =
        material && elementId.isEmpty() ? whyMaterialFailed(dialog) : QString();
    if (!showAddedOrWhy(elementId, kind, chosenTitle, why)) {
        return false;
    }
    if (material) {
        // What the writer asked the program to download comes after; the card of the new
        // material opens in the middle of the window, ready for its description
        if (dialog.downloadChosen()) {
            download(elementId, MaterialDownloader::policy() == MaterialDownloader::Policy::Ask);
        }
        onRequestOpenMaterialCard(elementId, true);
    }
    emit documentModified();
    return true;
}

QString NavigatorCoordinator::addTextChosen(const dialogs::NewFileDialog& dialog,
                                            const core::KindRef& kind, const QString& title) {
    // A text for publishers of its part, with its template
    if (const QString part = dialog.publishingPart(); !part.isEmpty()) {
        return m_book.addPublishingText(part, dialog.publishingTemplate(), title);
    }
    const core::ElementPlace at = dialog.place();
    return m_book.addElement(kind, title, at.place, at.groupId, at.index, dialog.takeInside(),
                             std::nullopt, dialog.status());
}

QString NavigatorCoordinator::whyMaterialFailed(const dialogs::NewFileDialog& dialog) {
    if (const QString file = dialog.materialFile(); !file.isEmpty()) {
        //: %1: the file the writer chose. In Polish: Nie udało się dodać kopii pliku do
        //: książki:\n%1\nSzczegóły są w dzienniku programu.
        return tr("The copy of the file could not be added to the book:\n%1\nThe program's "
                  "log has the details.")
            .arg(QDir::toNativeSeparators(file));
    }
    if (!dialog.materialPicture().isNull()) {
        //: In Polish: Nie udało się zapisać obrazu w książce. Szczegóły są w dzienniku
        //: programu.
        return tr("The picture could not be saved in the book. The program's log has the "
                  "details.");
    }
    return {};
}

bool NavigatorCoordinator::showAddedOrWhy(const QString& elementId, const core::KindRef& kind,
                                          const QString& title, const QString& why) {
    auto& logger = core::Logger::getInstance();
    // The messages name the kind added: "Working note added", "Could not add a story"
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(kind)}};
    if (elementId.isEmpty()) {
        logger.error("NavigatorCoordinator: Failed to add '{}'", title.toStdString());
        //: In Polish: Nie udało się dodać {kind:genitive}
        const QString heading = core::fillWords(tr("Add {Kind} Failed"), nouns);
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), heading,
                                        why.isEmpty() ? tr("Failed to save changes.") : why);
        return false;
    }
    logger.info("NavigatorCoordinator: Added '{}' (id={})", title.toStdString(),
                elementId.toStdString());
    showAdded(elementId, title);
    //: In Polish: Dodano {kind:accusative}: %1
    m_statusBar->showMessage(core::fillWords(tr("{Kind} added: %1"), nouns).arg(title), STATUS_MESSAGE_MS);
    return true;
}

void NavigatorCoordinator::onRequestAddHere() {
    onRequestAdd(addTargetHere());
}

void NavigatorCoordinator::onRequestNewChapter() {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    if (!project) {
        core::Logger::getInstance().warn(
            "NavigatorCoordinator: New chapter requested but no project open");
        return;
    }

    // Right after the element in front when its list can have a chapter there (in a part, the
    // kind of a chapter in it); else in the whole book, at the end of the main section
    AddTarget target = addTargetHere();
    const std::optional<core::ElementPlace> at =
        target.scope == AddTarget::Scope::Element ? project->placeOf(target.id) : std::nullopt;
    const core::KindRef chapter =
        at && at->place == core::BookPlace::Main ? pm.chapterKindFor(at->place, at->groupId)
                                                 : core::KindRef{};
    if (chapter && pm.newPlaceAfter(target.id, chapter)) {
        target.kind = chapter;
    } else {
        target = AddTarget{};
        target.kind = pm.chapterKindFor(core::BookPlace::Main);
    }
    // A chapter by its name: the small window of its title
    target.byName = true;
    onRequestAdd(target);
}

void NavigatorCoordinator::onRequestNewSpread() {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    const core::KindRef spread =
        pm.bookTypes().findKind(QString::fromLatin1(core::ProjectManager::BASE_PACKAGE),
                                QString::fromLatin1(core::SpreadData::KIND));
    if ((project == nullptr) || !spread) {
        core::Logger::getInstance().warn(
            "NavigatorCoordinator: New spread requested but no project open or no kind of it");
        return;
    }

    // Right after the element in front (a text, a spread on its card), else the one chosen in
    // the Navigator, when its list can have a spread there; else at the end of the main part
    AddTarget target = addTargetHere();
    if (target.scope != AddTarget::Scope::Element) {
        if (const QString chosen = chosenBookElement(*project); !chosen.isEmpty()) {
            target = AddTarget{};
            target.scope = AddTarget::Scope::Element;
            target.id = chosen;
        }
    }
    if (target.scope != AddTarget::Scope::Element || !pm.newPlaceAfter(target.id, spread)) {
        target = AddTarget{};
        target.scope = AddTarget::Scope::Section;
        target.place = core::BookPlace::Main;
    }
    target.kind = spread;
    // By its name: the small window of its title
    target.byName = true;
    onRequestAdd(target);
}

QString NavigatorCoordinator::chosenBookElement(const core::BookProject& project) const {
    if (m_centralTabs == nullptr) {
        return {};
    }
    const QWidget* front = DocumentWindows::of(*m_centralTabs).frontPage();
    QString chosen = front != nullptr ? front->property("elementId").toString() : QString();
    if (chosen.isEmpty() && m_navigatorPanel != nullptr) {
        chosen = m_navigatorPanel->currentElementId();
    }
    if (chosen.isEmpty()) {
        return {};
    }
    const std::optional<core::ElementPlace> at = project.placeOf(chosen);
    return at && at->place != core::BookPlace::Workshop ? chosen : QString();
}

AddTarget NavigatorCoordinator::addTargetHere() const {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    AddTarget target;  // The whole book
    const EditorPanel* editor = getCurrentEditor();
    if (!project || !editor) {
        return target;
    }
    const QString elementId = editor->property("elementId").toString();
    const core::ProjectElement* element = pm.findElement(elementId);
    const std::optional<core::ElementPlace> at = project->placeOf(elementId);
    if (!element || !at) {
        return target;  // A file of the book outside its text, or a file outside the book
    }

    // An element of the Workshop: the group of its kind; one of the book: right after it
    if (at->place == core::BookPlace::Workshop) {
        target.scope = AddTarget::Scope::Workshop;
        if (const core::KindRef kind = pm.kindOf(*element)) {
            target.kinds.append(kind);
            target.kind = kind;
        }
    } else {
        target.scope = AddTarget::Scope::Element;
        target.id = elementId;
    }
    return target;
}

void NavigatorCoordinator::showAdded(const QString& elementId, const QString& title) {
    auto& pm = m_book;

    // The new element is shown, also inside a collapsed part
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    const core::ProjectElement* element = pm.findElement(elementId);
    if (element != nullptr && pm.formOf(*element) == core::ElementForm::Window &&
        !pm.isMaterial(*element)) {
        onElementSelected(elementId, title);  // a mind map, a timeline: on its tab
        return;
    }
    if (!element || pm.formOf(*element) != core::ElementForm::Text) {
        return;
    }

    // A text opens in the editor, ready for writing at its start; a card on its form, with
    // the name selected, so that typing replaces the proposed one ("Character 3")
    onElementSelected(elementId, title);
    if (auto* card = qobject_cast<CardPanel*>(m_centralTabs->currentWidget());
        card != nullptr && card->elementId() == elementId) {
        card->page()->focusName();
        return;
    }
    if (EditorPanel* editor = getCurrentEditor();
        editor != nullptr && editor->property("elementId").toString() == elementId) {
        editor->getBookEditor()->setCursorPosition(editor::CursorPosition{});
        editor->getBookEditor()->setFocus(Qt::OtherFocusReason);
    }
}

void NavigatorCoordinator::onRequestRenameNode(const QString& itemType) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::BookProject* project = pm.project();
    const core::ProjectBook* book = pm.book();
    const bool workshop = itemType == QLatin1String("workshop");
    if (!project || !book || (!workshop && itemType != QLatin1String("book"))) {
        logger.warn("NavigatorCoordinator: No node to rename: {}", itemType.toStdString());
        return;
    }

    const QString currentName =
        workshop ? NavigatorPanel::workshopName(*project) : NavigatorPanel::bookName(*book);
    dialogs::RenameElementDialog dialog(
        currentName, workshop ? QStringLiteral("structure.workshop") : QStringLiteral("structure.book"),
        qobject_cast<QWidget*>(parent()));
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QString newName = dialog.name();
    if (newName.isEmpty() || newName == currentName) {
        return;  // No change
    }

    // The default name is no name of the writer's own: it follows the language of the program
    const QString defaultName = workshop ? NavigatorPanel::workshopName(core::BookProject{})
                                         : NavigatorPanel::bookName(core::ProjectBook{});
    const QString name = newName == defaultName ? QString() : newName;
    if (!(workshop ? pm.setWorkshopName(name) : pm.setBookName(name))) {
        logger.error("NavigatorCoordinator: Failed to save the project after renaming the {}",
                     itemType.toStdString());
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), tr("Rename Failed"),
                                        tr("Failed to save changes."));
        return;
    }
    logger.info("NavigatorCoordinator: Renamed the {} '{}' to '{}'", itemType.toStdString(),
                currentName.toStdString(), newName.toStdString());

    refreshNavigator();
    m_statusBar->showMessage(tr("Renamed to '%1'").arg(newName), 2000);
    emit documentModified();
}

void NavigatorCoordinator::onRequestWorkshopGrouped(bool grouped) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::BookProject* project = pm.project();
    if (!project) {
        logger.warn("NavigatorCoordinator: Workshop grouping requested but no project open");
        return;
    }
    if (project->workshop.grouped == grouped) {
        return;
    }
    if (!pm.setWorkshopGrouped(grouped)) {
        logger.error("NavigatorCoordinator: Failed to save the project after grouping the "
                     "Workshop");
        //: In Polish: Nie udało się zmienić grupowania
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()),
                                        tr("Grouping Failed"), tr("Failed to save changes."));
        refreshNavigator();  // The check of its menu shows the Workshop as it still is
        return;
    }
    logger.info("NavigatorCoordinator: Workshop {}", grouped ? "grouped" : "not grouped");

    refreshNavigator();
    m_statusBar->showMessage(grouped
                                 //: In Polish: Warsztat jest pogrupowany
                                 ? tr("Workshop grouped")
                                 //: In Polish: Warsztat nie jest pogrupowany
                                 : tr("Workshop not grouped"),
                             2000);
    emit documentModified();
}

void NavigatorCoordinator::onRequestOpenMaterial(const QString& elementId) {
    const auto& pm = m_book;
    const core::ProjectElement* element = pm.findElement(elementId);
    if (!element) {
        core::Logger::getInstance().warn("NavigatorCoordinator: No material to open: {}",
                                         elementId.toStdString());
        return;
    }
    // A page, and a picture on the web without a copy: the program shows no web pages, so the
    // browser opens it, unless the settings say its card. A material without a file and an
    // address has nothing to open elsewhere: its card.
    const auto& settings = core::SettingsManager::getInstance();
    const MaterialSource source = materialSourceOf(*element);
    if (source == MaterialSource::None) {
        onRequestOpenMaterialCard(elementId);
        return;
    }
    if (source == MaterialSource::Page ||
        (source == MaterialSource::WebPicture && element->file.isEmpty())) {
        if (settings.get<std::string>(NavigatorPanel::OPEN_PAGES_SETTING, "browser") == "card") {
            onRequestOpenMaterialCard(elementId);
        } else {
            onRequestOpenInBrowser(elementId);
        }
        return;
    }
    // A PDF file opens on its preview tab, unless the settings say the system program or the
    // program has no preview of PDF files
    const QString path = pm.filePathOf(*element);
    if (PdfFiles::isPdf(path)) {
        if (PdfFiles::opensInPreview()) {
            onRequestPreview(elementId);
        } else {
            onRequestOpenWithSystem(elementId);
        }
        return;
    }
    // A picture, also the copy of one from the web, opens on its preview tab, which also says
    // why it shows none; the program has no preview of the other files
    const bool card =
        settings.get<std::string>(NavigatorPanel::OPEN_MATERIALS_SETTING, "card") != "system";
    if (card && MaterialFile::of(path).picture) {
        onRequestPreview(elementId);
    } else {
        onRequestOpenWithSystem(elementId);
    }
}

void NavigatorCoordinator::onRequestOpenMaterialCard(const QString& elementId,
                                                     bool description) {
    const auto& pm = m_book;
    const core::ProjectElement* element = pm.findElement(elementId);
    if (!element || !pm.isMaterial(*element)) {
        return;
    }
    MaterialCardPanel* card = nullptr;
    for (MaterialCardPanel* open : materialCards()) {
        if (open->elementId() == elementId) {
            card = open;
        }
    }
    if (!card) {
        card = new MaterialCardPanel(m_book, elementId, m_centralTabs);
        MaterialPage* page = card->page();
        connect(page, &MaterialPage::requestPreview, this,
                &NavigatorCoordinator::onRequestPreview);
        connect(page, &MaterialPage::requestOpenWithSystem, this,
                &NavigatorCoordinator::onRequestOpenWithSystem);
        connect(page, &MaterialPage::requestOpenLink, this,
                &NavigatorCoordinator::onRequestOpenLink);
        connect(page, &MaterialPage::requestOpenInBrowser, this,
                &NavigatorCoordinator::onRequestOpenInBrowser);
        connect(page, &MaterialPage::requestSaveCopy, this,
                &NavigatorCoordinator::onRequestSaveCopy);
        connect(page, &MaterialPage::changed, this, &NavigatorCoordinator::onMaterialChanged);
        connect(page, &MaterialPage::message, this,
                [this](const QString& text) { m_statusBar->showMessage(text, 2000); });
        connect(page, &MaterialPage::requestOpenCard, this,
                [this](const QString& id) { onRequestOpenMaterialCard(id); });
        connect(page, &MaterialPage::requestNewQuote, this,
                &NavigatorCoordinator::onRequestNewQuote);
        connect(page, &MaterialPage::requestSourceSettings, this,
                &NavigatorCoordinator::sourceSettingsRequested);
        connect(page, &MaterialPage::requestShowPage, this,
                &NavigatorCoordinator::onRequestShowPage);
        page->setDownloading(elementId, m_downloader->isFetching(elementId));
        m_centralTabs->addTab(
            card, core::ArtProvider::getInstance().getIcon(card->property("tabIconId").toString()),
            element->title);
    }
    m_centralTabs->setCurrentWidget(card);
    if (description) {
        card->page()->focusDescription();
    } else {
        card->page()->focusFirstField();
    }
}

void NavigatorCoordinator::onRequestOpenInBrowser(const QString& elementId) {
    const auto& pm = m_book;
    const core::ProjectElement* element = pm.findElement(elementId);
    if (!element || element->url.isEmpty()) {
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
    m_statusBar->showMessage(tr("Opened: %1").arg(element->title), 2000);
}

void NavigatorCoordinator::onRequestSaveCopy(const QString& elementId) {
    if (MaterialDownloader::policy() != MaterialDownloader::Policy::Never) {
        download(elementId, true);
    }
}

void NavigatorCoordinator::download(const QString& elementId, bool asked) {
    const auto& pm = m_book;
    const core::ProjectElement* element = pm.findElement(elementId);
    if (!element || element->url.isEmpty() || m_downloader->isFetching(elementId)) {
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
        m_notifications->notify({.title=tr("Materials"), .text=text, .kind=Notification::Kind::Warning});
    } else {
        m_statusBar->showMessage(text, MATERIALS_MESSAGE_MS);
    }
}

void NavigatorCoordinator::onDownloadFinished(const MaterialDownloader::Result& result) {
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());
    const bool asked = m_askedDownloads.remove(result.elementId);
    showDownloading(result.elementId);
    // Deleted or closed meanwhile, or in a book that cannot change now
    const core::ProjectElement* element = pm.findElement(result.elementId);
    if (element == nullptr || element->url != result.url.toString() || pm.isReadOnly()) {
        return;
    }
    const QString title = element->title;
    if (!result.error.isEmpty()) {
        sayDownloadFailed(*element, result.error, asked);
        return;
    }

    if (result.picture) {
        if (!element->file.isEmpty()) {
            return;
        }
        if (!pm.setMaterialCopy(result.elementId, result.data, result.fileName)) {
            dialogs::MessageDialog::warning(
                window, tr("Download Failed"),
                //: In Polish: Nie udało się zapisać kopii obrazu w książce. Szczegóły są w
                //: dzienniku programu.
                tr("The copy of the picture could not be saved in the book. The program's log "
                   "has the details."));
            return;
        }
        //: In Polish: Zapisano kopię obrazu: %1
        m_statusBar->showMessage(tr("Copy of the picture saved: %1").arg(title),
                                 MATERIALS_MESSAGE_MS);
    } else {
        // The title of the page replaces the one its address gave, not the writer's own
        if (result.title.isEmpty() || result.title == title ||
            title != titleOfAddress(result.url)) {
            if (result.title.isEmpty() && asked) {
                //: %1: the material. In Polish: Program nie znalazł tytułu na stronie
                //: materiału „%1”.
                m_statusBar->showMessage(
                    tr("The program found no title on the page of \"%1\".").arg(title),
                    MATERIALS_MESSAGE_MS);
            }
            return;
        }
        if (!pm.renameElement(result.elementId, result.title)) {
            dialogs::MessageDialog::warning(window, tr("Rename Failed"),
                                            tr("Failed to save changes."));
            return;
        }
        //: In Polish: Tytuł ze strony: %1
        m_statusBar->showMessage(tr("Title from the page: %1").arg(result.title),
                                 MATERIALS_MESSAGE_MS);
    }
    onMaterialChanged(result.elementId);
    emit documentModified();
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
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* editor = qobject_cast<EditorPanel*>(page);
        if (editor != nullptr && editor->property("elementId").toString() == m_lastChapterId) {
            return editor;
        }
    }
    return nullptr;
}

void NavigatorCoordinator::onRequestQuoteFromPreview(const QString& sourceId, const QString& text,
                                                     const QString& page) {
    auto& pm = m_book;
    const core::ProjectElement* source = pm.findElement(sourceId);
    if (source == nullptr || !pm.isProjectOpen() || pm.isReadOnly()) {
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
    if (source == nullptr || !pm.isProjectOpen() || pm.isReadOnly()) {
        return {};
    }
    const core::KindRef kind = pm.bookTypes().findKind(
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

QList<MaterialCardPanel*> NavigatorCoordinator::materialCards() const {
    QList<MaterialCardPanel*> cards;
    for (int i = 0; i < m_centralTabs->count(); ++i) {
        if (auto* card = qobject_cast<MaterialCardPanel*>(m_centralTabs->widget(i))) {
            cards << card;
        }
    }
    return cards;
}

core::KindRef NavigatorCoordinator::materialKind(const QString& kindId) const {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    if (!project) {
        return {};
    }
    core::KindRef first;
    for (const core::KindRef& kind : project->kindsIn(pm.bookTypes(), core::BookPlace::Workshop)) {
        if (!kind.kind->isMaterial() || !core::ProjectManager::canAdd(kind)) {
            continue;
        }
        if (kind.kind->id == kindId) {
            return kind;
        }
        if (!first) {
            first = kind;
        }
    }
    return first;
}

void NavigatorCoordinator::onRequestAddMaterials(const IncomingMaterials& incoming,
                                                 const QString& link) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());
    if (!pm.isProjectOpen() || pm.isReadOnly() || !materialKind(QString())) {
        logger.warn("NavigatorCoordinator: No materials can be added now");
        return;
    }
    if (!incoming.hasMaterials()) {
        //: Ctrl+V in the Navigator with a text on the clipboard. In Polish: W schowku nie ma
        //: pliku, adresu internetowego ani obrazu, więc niczego nie dodano.
        m_statusBar->showMessage(tr("The clipboard has no file, web address or picture, so "
                                    "nothing was added."),
                                 MATERIALS_MESSAGE_MS);
        return;
    }

    // The kind of each of them is that of its source: a picture, a web page, a document...
    const auto kindOfFile = [this](const QString& file) {
        return materialKind(core::MaterialKinds::ofFile(file));
    };
    const auto kindOfAddress = [this](const QUrl& address) {
        return materialKind(core::MaterialKinds::ofSource(address, QString()));
    };
    const core::KindRef pictureKind =
        materialKind(QString::fromLatin1(core::MaterialKinds::PICTURE));

    // Each of them in the Add Element window, filled and on its kind; Cancel stops the rest
    if (NavigatorPanel::quickMaterials() == QLatin1String("window")) {
        const auto targetOf = [](const core::KindRef& kind) {
            AddTarget target;
            target.scope = AddTarget::Scope::Workshop;
            target.kinds = {kind};
            target.kind = kind;
            return target;
        };
        const QStringList links = link.isEmpty() ? QStringList() : QStringList{link};
        bool going = true;
        for (const QString& file : incoming.files) {
            going = going &&
                    addWithWindow(targetOf(kindOfFile(file)), [&](dialogs::NewFileDialog& dialog) {
                        dialog.setMaterialFile(file);
                        dialog.setMaterialLinks(links);
                    });
        }
        for (const QUrl& address : incoming.addresses) {
            going = going && addWithWindow(targetOf(kindOfAddress(address)),
                                           [&](dialogs::NewFileDialog& dialog) {
                                               dialog.setMaterialAddress(address);
                                               dialog.setMaterialLinks(links);
                                           });
        }
        if (going && !incoming.picture.isNull()) {
            addWithWindow(targetOf(pictureKind), [&](dialogs::NewFileDialog& dialog) {
                dialog.setMaterialPicture(incoming.picture);
                dialog.setMaterialLinks(links);
            });
        }
        return;
    }

    // At once: a copy of each file, each address, and the picture saved as a PNG file
    const QStringList links = link.isEmpty() ? QStringList() : QStringList{link};
    const bool downloads = MaterialDownloader::policy() == MaterialDownloader::Policy::Always;
    QList<core::NewMaterial> materials;
    QList<core::KindRef> kinds;
    QStringList hows;
    for (const QString& file : incoming.files) {
        core::NewMaterial material;
        material.title = QFileInfo(file).completeBaseName();
        material.filePath = file;
        materials << material;
        kinds << kindOfFile(file);
        //: What a material dropped on the Navigator is. In Polish: kopia pliku w książce
        hows << tr("a copy of the file in the book");
    }
    for (const QUrl& address : incoming.addresses) {
        core::NewMaterial material;
        material.title = titleOfAddress(address);
        material.url = address.toString();
        materials << material;
        kinds << kindOfAddress(address);
        if (core::MaterialKinds::isPictureAddress(address)) {
            //: What a material dropped on the Navigator is. In Polish: adres obrazu
            hows << tr("the address of a picture");
        } else {
            //: What a material dropped on the Navigator is. In Polish: adres strony
            hows << tr("the address of a page");
        }
    }
    if (!incoming.picture.isNull()) {
        const QDateTime now = QDateTime::currentDateTime();
        core::NewMaterial material;
        material.title = IncomingMaterials::pictureTitle(now);
        material.fileName = IncomingMaterials::pictureFileName(now);
        material.data = IncomingMaterials::pngOf(incoming.picture);
        materials << material;
        kinds << pictureKind;
        //: In Polish: obraz zapisany w książce
        hows << tr("a picture saved in the book");
    }

    QStringList added;
    QStringList titles;
    QStringList addedHows;
    QList<core::KindRef> addedKinds;
    QStringList failed;
    QList<core::KindRef> failedKinds;
    for (qsizetype i = 0; i < materials.size(); ++i) {
        core::NewMaterial& material = materials[i];
        material.links = links;
        const QString elementId = pm.addMaterial(material, kinds.at(i));
        if (elementId.isEmpty()) {
            failed << (!material.filePath.isEmpty() ? QDir::toNativeSeparators(material.filePath)
                       : !material.url.isEmpty()    ? material.url
                                                    : material.title);
            failedKinds << kinds.at(i);
            continue;
        }
        logger.info("NavigatorCoordinator: Material added at once: '{}' (id={})",
                    material.title.toStdString(), elementId.toStdString());
        added << elementId;
        titles << material.title;
        addedHows << hows.at(i);
        addedKinds << kinds.at(i);
        if (downloads && !material.url.isEmpty()) {
            download(elementId, false);
        }
    }

    if (!added.isEmpty()) {
        // The Navigator shows the new materials, and the Properties panel the last one
        refreshNavigator();
        for (const QString& elementId : std::as_const(added)) {
            m_navigatorPanel->revealElement(elementId);
        }
        const core::KindRef kind = oneKindOf(addedKinds);
        const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(kind)}};
        const QString linked = links.isEmpty() ? QString() : linkName(m_book, links.constFirst());
        // The group they went to: that of their kind, or Materials for several kinds
        //: The node of the Navigator with the materials of several kinds added at once. In
        //: Polish: Materiały
        const QString several = tr("Materials");
        const QString groupName = kind ? kind.kind->plural.text(programLanguage()) : several;
        QString message;
        if (added.size() == 1 && linked.isEmpty()) {
            //: %1: the title, %2: what it is, e.g. "a copy of the file in the book".
            //: In Polish: Dodano {kind:accusative}: %1 – %2
            message = core::fillWords(tr("{Kind} added: %1 – %2"), nouns)
                          .arg(titles.constFirst(), addedHows.constFirst());
        } else if (added.size() == 1) {
            //: %1: the title, %2: what it is, e.g. "a copy of the file in the book", %3: the
            //: element or the section it is linked with. In Polish: Dodano
            //: {kind:accusative}: %1 – %2, powiązan{kind:m=y|f=a|n=e|p=e} z „%3”
            message = core::fillWords(tr("{Kind} added: %1 – %2, linked with \"%3\""), nouns)
                          .arg(titles.constFirst(), addedHows.constFirst(), linked);
        } else if (linked.isEmpty()) {
            //: %1: the group of the materials in the Navigator, %2: their titles. In Polish:
            //: Dodano do grupy „%1”: %2
            message = tr("Added to \"%1\": %2").arg(groupName, titles.join(QStringLiteral(", ")));
        } else {
            //: %1: the group of the materials in the Navigator, %2: their titles, %3: the
            //: element or the section they are linked with. In Polish: Dodano do grupy „%1”:
            //: %2; wszystkie powiązane z „%3”
            message = tr("Added to \"%1\": %2; all linked with \"%3\"")
                          .arg(groupName, titles.join(QStringLiteral(", ")), linked);
        }
        m_statusBar->showMessage(message, MATERIALS_MESSAGE_MS);
        emit documentModified();
    }
    if (!failed.isEmpty()) {
        const core::KindRef kind = oneKindOf(failedKinds);
        const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(kind)}};
        //: The title of the message about materials of several kinds that could not be added.
        //: In Polish: Nie udało się dodać materiałów
        const QString several = tr("Add Materials Failed");
        dialogs::MessageDialog::warning(
            window, kind ? core::fillWords(tr("Add {Kind} Failed"), nouns) : several,
            //: %1: the files or the addresses, one in a line. In Polish: Nie udało się dodać
            //: do książki:\n%1\nSzczegóły są w dzienniku programu.
            tr("These could not be added to the book:\n%1\nThe program's log has the details.")
                .arg(pathLines(failed)));
    }
}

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

void NavigatorCoordinator::onRequestOpenLink(const QString& link) {
    const auto& pm = m_book;
    const core::BookProject* project = pm.project();
    if (!project) {
        return;
    }
    if (const std::optional<core::BookPlace> section = project->linkedSection(link)) {
        m_navigatorPanel->revealSection(*section);
        return;
    }
    const core::ProjectElement* element = pm.findElement(link);
    if (!element) {
        return;
    }
    if (pm.isMaterial(*element)) {
        onRequestOpenMaterial(link);
        return;
    }
    // Shown where it is in the book; a text opens in the editor too, an element of a module
    // on its tab
    m_navigatorPanel->revealElement(link);
    if (pm.formOf(*element) != core::ElementForm::Group) {
        onElementSelected(link, element->title);
    }
}

void NavigatorCoordinator::onRequestOpenWithSystem(const QString& elementId) {
    const auto& pm = m_book;
    const core::ProjectElement* element = pm.findElement(elementId);
    if (!element) {
        core::Logger::getInstance().warn("NavigatorCoordinator: No material to open: {}",
                                         elementId.toStdString());
        return;
    }

    const QString path = pm.filePathOf(*element);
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
    m_statusBar->showMessage(tr("Opened: %1").arg(element->title), 2000);
}

NavigatorCoordinator::NewFile NavigatorCoordinator::onRequestNewFile(const QString& untitled) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: New file requested but no project open");
        return {};
    }

    // The writer chooses the kind, the title and the place, or an empty text file
    dialogs::NewFileDialog dialog(dialogs::NewFileDialog::openBook(m_book, untitled),
                                  pm.bookTypes(), window);
    if (dialog.exec() != QDialog::Accepted) {
        return {};
    }
    const QString title = dialog.title();
    if (dialog.outsideBook()) {
        return {NewFile::Made::OutsideFile, title};
    }

    // An empty text file of the book is no element of its text: it goes to "Other Files"
    if (dialog.emptyFileInBook()) {
        const QString fileId = pm.addBookFile(title);
        if (fileId.isEmpty()) {
            logger.error("NavigatorCoordinator: Failed to add the file '{}'", title.toStdString());
            //: In Polish: Nie udało się dodać pliku
            dialogs::MessageDialog::warning(window, tr("Add File Failed"),
                                            tr("Failed to save changes."));
            return {};
        }
        logger.info("NavigatorCoordinator: New file of the book '{}' (id={})",
                    title.toStdString(), fileId.toStdString());
        refreshNavigator();
        m_navigatorPanel->revealElement(fileId);
        onElementSelected(fileId, title);
        //: An empty text file added to the files of the book outside its text. In Polish:
        //: Dodano plik do grupy „Inne pliki”: %1
        m_statusBar->showMessage(tr("File added to Other Files: %1").arg(title), STATUS_MESSAGE_MS);
        emit documentModified();
        return {NewFile::Made::BookFile, title};
    }

    const core::KindRef kind = dialog.kind();
    const core::ElementPlace at = dialog.place();
    // The messages name the kind added: "Story added", "Could not add a story"
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(kind)}};

    // ProjectManager makes the chapter file of the element and saves the project at once
    const QString elementId = pm.addElement(kind, title, at.place, at.groupId, at.index);
    if (elementId.isEmpty()) {
        logger.error("NavigatorCoordinator: Failed to add '{}'", title.toStdString());
        //: In Polish: Nie udało się dodać {kind:genitive}
        dialogs::MessageDialog::warning(window, core::fillWords(tr("Add {Kind} Failed"), nouns),
                                        tr("Failed to save changes."));
        return {};
    }
    logger.info("NavigatorCoordinator: New file '{}' (id={})", title.toStdString(),
                elementId.toStdString());

    // The new element is shown, also inside a collapsed part, and opens in the editor
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    onElementSelected(elementId, title);
    //: In Polish: Dodano {kind:accusative}: %1
    m_statusBar->showMessage(core::fillWords(tr("{Kind} added: %1"), nouns).arg(title), STATUS_MESSAGE_MS);
    emit documentModified();
    return {NewFile::Made::Element, title};
}

void NavigatorCoordinator::onRequestShowSections(bool shown) {
    const core::ProjectBook* book = m_book.book();
    if (!book) {
        core::Logger::getInstance().warn(
            "NavigatorCoordinator: Show sections requested but no project open");
        return;
    }

    // The elements stay in their sections; only the Navigator shows them another way
    core::BookSections sections = book->sections();
    sections.shown = shown;
    onRequestSections(sections);
}

void NavigatorCoordinator::onRequestSections(const core::BookSections& sections) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::ProjectBook* book = pm.book();
    if (!book) {
        logger.warn("NavigatorCoordinator: Sections requested but no project open");
        return;
    }
    const core::BookSections previous = book->sections();
    if (sections == previous) {
        return;
    }

    const bool showing = sections.shown && !previous.shown;
    const bool hiding = !sections.shown && previous.shown;
    if (!pm.setSections(sections)) {
        logger.error("NavigatorCoordinator: Failed to save the project after changing sections");
        const QString title = showing  ? tr("Show Sections Failed")
                              : hiding ? tr("Hide Sections Failed")
                                       : tr("Rename Sections Failed");
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), title,
                                        tr("Failed to save changes."));
        m_propertiesPanel->refresh();  // its fields show the sections the book still has
        return;
    }
    logger.info("NavigatorCoordinator: Sections {}, names: {}",
                pm.book()->partsLayer ? "shown" : "hidden",
                pm.book()->sectionSet.toStdString());

    refreshNavigator();
    if (showing) {
        // The sections come back as when the book opens: the main one expanded
        QStringList expanded = m_navigatorPanel->expandedItemIds();
        expanded << QStringLiteral("type:section_body:%1")
                        .arg(pm.book()->sectionName(core::BookPlace::Main));
        m_navigatorPanel->setExpandedItemIds(expanded);
    }
    if (hiding && m_propertiesPanel->currentPage() == PropertiesPanel::Page::Section) {
        // A hidden section has no item to show the properties of
        m_propertiesPanel->showProjectProperties();
    } else {
        m_propertiesPanel->refresh();
    }
    m_statusBar->showMessage(showing  ? tr("Sections shown")
                             : hiding ? tr("Sections hidden")
                                      : tr("Sections renamed"),
                             2000);
    emit documentModified();
}

void NavigatorCoordinator::onRequestRenameSection(const QString& sectionType) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::ProjectBook* book = pm.book();
    const SectionItem* section = sectionItem(sectionType);
    if (!book || !section) {
        logger.warn("NavigatorCoordinator: No section to rename: {}", sectionType.toStdString());
        return;
    }

    const QString currentName = book->sectionName(section->place);
    dialogs::RenameElementDialog dialog(currentName, QLatin1String(section->iconId),
                                        qobject_cast<QWidget*>(parent()));
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QString newName = dialog.name();
    if (newName.isEmpty() || newName == currentName) {
        return;  // No change
    }

    // The section gets the writer's own name; the other two keep the names they have
    core::BookSections sections = book->sections();
    sections.set = QString::fromLatin1(core::ProjectBook::CUSTOM_SECTIONS);
    sections.names.clear();
    for (const SectionItem& item : SECTION_ITEMS) {
        sections.names << (item.place == section->place ? newName
                                                         : book->sectionName(item.place));
    }
    if (!pm.setSections(sections)) {
        logger.error("NavigatorCoordinator: Failed to save the project after renaming a section");
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), tr("Rename Failed"),
                                        tr("Failed to save changes."));
        return;
    }
    logger.info("NavigatorCoordinator: Renamed section '{}' to '{}'",
                currentName.toStdString(), newName.toStdString());

    refreshNavigator();
    m_propertiesPanel->refresh();
    m_statusBar->showMessage(tr("Renamed to '%1'").arg(newName), 2000);
    emit documentModified();
}

} // namespace kalahari::gui
