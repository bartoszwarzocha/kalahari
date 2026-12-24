// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog.cpp
/// @brief File > Import > DOCX, Markdown, Plain Text and Scrivener Project: the window, its
/// tabs, the format and what follows it, and the parts the tabs are built of

#include "kalahari/gui/dialogs/import_book_dialog.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/extension_points.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/archive_dialogs.h"
#include "kalahari/gui/dialogs/detail/import_book_dialog_internal.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/settings_dialog.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QShowEvent>
#include <QTabWidget>

#include <algorithm>
#include <exception>
#include <memory>
#include <utility>
#include <vector>

namespace kalahari::gui::dialogs {

using import_book::chooseData;
using import_book::PLUGIN_ROLE;

namespace {

/// How much higher than its content asks for the window opens (within the screen): the lists
/// of the files, the place, the texts and the styles take the room
constexpr int EXTRA_HEIGHT = 100;
/// The width of the window in the letters of a text: the remarks in fewer lines
constexpr int WIDTH_IN_LETTERS = 140;
/// The widest the window starts: with its frame it fits a screen of 1366x768 at 150%
constexpr int MAX_START_WIDTH = 880;

/// The icon of the heading of the window of @p format
QString formatIcon(ImportFormat format) {
    switch (format) {
        case ImportFormat::PlainText:
            return QStringLiteral("file.import.text");
        case ImportFormat::Markdown:
            return QStringLiteral("file.import.markdown");
        case ImportFormat::Plugin:
            return QStringLiteral("file.import.plugin");
        case ImportFormat::Scrivener:
            return QStringLiteral("file.import.scrivener");
        case ImportFormat::Docx:
            break;
    }
    return QStringLiteral("file.import.docx");
}

/// The tab of the options of the format @p id of a plugin, on @p parent; nullptr when the
/// plugin has none or cannot make it
QWidget* newPluginPage(const QString& id, QWidget* parent) {
    const std::shared_ptr<core::IImporter> importer = importerOf(id);
    if (!importer) {
        return nullptr;
    }
    try {
        return importer->createOptionsPage(id.toStdString(), parent);
    } catch (const std::exception& error) {
        core::Logger::getInstance().error("Import: the options of the format {}: {}",
                                          id.toStdString(), error.what());
    }
    return nullptr;
}

/// The name of the format @p id of a plugin
QString pluginFormatName(const QString& id) {
    const std::vector<PluginImportFormat> formats = pluginImportFormats();
    const auto format = std::ranges::find_if(
        formats, [&id](const PluginImportFormat& each) { return each.id == id; });
    return format != formats.cend() ? format->name : QString();
}

}  // namespace

// =============================================================================
// The parts of the tabs
// =============================================================================

namespace import_book {

void chooseData(QComboBox* box, const QVariant& data, int role) {
    const int index = box->findData(data, role);
    box->setCurrentIndex(index >= 0 ? index : 0);
}

QGridLayout* newTab(QTabWidget* tabs, const QString& title) {
    auto* page = new QWidget(tabs);
    auto* grid = new QGridLayout(page);
    grid->setColumnStretch(1, 1);
    tabs->addTab(page, title);
    return grid;
}

void endTab(QGridLayout* grid) {
    grid->setRowStretch(grid->rowCount(), 1);
}

void stretchRow(QGridLayout* grid, int row) {
    grid->setRowStretch(row, 1);
    // A label of its own, not a field across the columns, which would then keep its height
    QLayoutItem* label = grid->itemAtPosition(row, 0);
    if (label != nullptr && label != grid->itemAtPosition(row, 1)) {
        label->setAlignment((label->alignment() & Qt::AlignHorizontal_Mask) | Qt::AlignTop);
    }
}

QPushButton* newButton(const QString& text, QWidget* parent) {
    auto* button = new QPushButton(text, parent);
    button->setAutoDefault(false);
    return button;
}

QLabel* newLabel(const QString& text, QWidget* buddy, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setBuddy(buddy);
    return label;
}

QWidget* newLine(QWidget* parent, const QList<QWidget*>& widgets, bool stretch) {
    auto* line = new QWidget(parent);
    auto* layout = new QHBoxLayout(line);
    layout->setContentsMargins(0, 0, 0, 0);
    for (QWidget* widget : widgets) {
        widget->setParent(line);
        layout->addWidget(widget);
    }
    if (stretch) {
        layout->addStretch(1);
    }
    return line;
}

}  // namespace import_book

// =============================================================================
// The window
// =============================================================================

ImportBookDialog::ImportBookDialog(const Book& book, const core::BookTypeRegistry& registry,
                                   ImportFormat format, const QStringList& files, Actions actions,
                                   QWidget* parent)
    : ImportBookDialog(book, registry, format, QString(), files, std::move(actions), parent) {}

ImportBookDialog::ImportBookDialog(const Book& book, const core::BookTypeRegistry& registry,
                                   const QString& plugin, const QStringList& files,
                                   Actions actions, QWidget* parent)
    : ImportBookDialog(book, registry, ImportFormat::Plugin, plugin, files, std::move(actions),
                       parent) {}

ImportBookDialog::ImportBookDialog(Book book, const core::BookTypeRegistry& registry,
                                   ImportFormat format, const QString& plugin,
                                   const QStringList& files, Actions actions, QWidget* parent)
    : ArchiveDialog(parent),
      m_book(std::move(book)),
      m_registry(registry),
      m_actions(std::move(actions)),
      m_types(bookTypes(registry)),
      m_filling(true) {
    //: The title of the window of File > Import > DOCX, Markdown and Plain Text. In Polish:
    //: Importuj tekst
    setHeading(tr("Import Text"));
    setCompactHeading(true);
    setMinimumWidth(
        std::max(minimumWidth(),
                 std::min(widthOfLetters(fontMetrics(), WIDTH_IN_LETTERS), MAX_START_WIDTH)));
    //: The tooltip of the gear of the window of the import. In Polish: Ustawienia importu
    addSettingsButton(QString::fromLatin1(SettingsDialog::IMPORT_PAGE), tr("Import Settings"));

    m_tabs = new FittingTabs(this);
    fieldsLayout()->addWidget(m_tabs);
    buildFileTab();
    buildPlaceTab();
    buildDivisionTab();
    buildStylesTab();
    buildCleanupTab();
    buildExtrasTab();
    buildResultLinks();

    //: In Polish: Postęp i wynik pokażą się tutaj.
    setHint(tr("The progress and the result will show here."));
    //: The button that imports the texts. In Polish: Importuj
    setAcceptText(tr("Import"));

    showBook();
    chooseData(m_formatBox, static_cast<int>(format));
    if (format == ImportFormat::Plugin) {
        chooseData(m_formatBox, plugin, PLUGIN_ROLE);
    }
    m_filling = false;

    connectFields();
    m_filling = true;
    loadChoices();
    showTarget();
    m_filling = false;
    showPluginPage();  // before the plugin reads the files with its options
    setFiles(files);
    showFormat();
    m_tabs->setCurrentIndex(0);
    // Without files the window opens at Add...: Enter chooses them (test of 24.11)
    if (m_files.empty()) {
        m_addButton->setFocus();
    }
}

ImportBookDialog::~ImportBookDialog() {
    if (m_settingsListener >= 0) {
        core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
    }
}

QList<ImportBookDialog::BookType> ImportBookDialog::bookTypes(
    const core::BookTypeRegistry& registry) {
    QList<BookType> types;
    const QString language = programLanguage();
    for (const core::BookTypePackage* type : registry.bookTypes()) {
        types.append({.id = type->id, .name = type->name.text(language)});
    }
    return types;
}

void ImportBookDialog::showEvent(QShowEvent* event) {
    ArchiveDialog::showEvent(event);
    if (event->spontaneous() || m_grown) {
        return;
    }
    // Higher than the content asks for, within the screen: the lists show more rows
    m_grown = true;
    resizeOnScreen(QSize(width(), height() + EXTRA_HEIGHT));
}

void ImportBookDialog::connectFields() {
    connect(m_formatBox, &QComboBox::currentIndexChanged, this, [this]() {
        if (!m_filling) {
            formatChanged();
        }
    });
    // The options of a plugin read the files again when their tab goes to the back
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int tab) {
        const QWidget* left = m_tabs->widget(m_tab);
        m_tab = tab;
        if (left != nullptr && left == m_pluginPages.value(pluginFormat())) {
            readAgain();
        }
    });
    connectFileFields();
    connectPlaceFields();
    connectDivisionFields();
    connectStyleFields();
    connectExtrasFields();
}

void ImportBookDialog::updateFields() {
    if (m_filling) {
        return;
    }
    showFileButtons();
    showTextsNotes();
    const bool placeUsable = checkPlace();
    const bool readable =
        std::ranges::any_of(m_files, [](const ImportFile& file) { return file.isRead(); });
    const bool anyText = std::ranges::any_of(m_rows, [](const ImportRow& row) {
        return !row.piece.part && row.checked;
    });
    acceptButton()->setEnabled(readable && anyText && placeUsable &&
                               fullKinds(m_rows, m_kinds).isEmpty());
}

// =============================================================================
// The format
// =============================================================================

ImportFormat ImportBookDialog::format() const {
    return static_cast<ImportFormat>(m_formatBox->currentData().toInt());
}

QString ImportBookDialog::pluginFormat() const {
    return format() == ImportFormat::Plugin ? m_formatBox->currentData(PLUGIN_ROLE).toString()
                                            : QString();
}

void ImportBookDialog::setFormat(ImportFormat format) {
    if (this->format() != format) {
        const QScopedValueRollback<bool> filling(m_filling, true);
        chooseData(m_formatBox, static_cast<int>(format));
    }
    formatChanged();
}

void ImportBookDialog::setPluginFormat(const QString& id) {
    {
        const QScopedValueRollback<bool> filling(m_filling, true);
        chooseData(m_formatBox, id, PLUGIN_ROLE);
    }
    formatChanged();
}

void ImportBookDialog::formatChanged() {
    {
        const QScopedValueRollback<bool> filling(m_filling, true);
        loadChoices();
    }
    m_suggestSplit = true;
    dropFailure();
    showFormat();
    readFiles();
}

void ImportBookDialog::showFormat() {
    const ImportFormat now = format();
    setHeadingIcon(formatIcon(now));
    showFileFormat(now);
    showDivisionFormat(now);
    showStylesFormat(now);
    showPluginPage();
    showExtrasFormat(now);
    updateFields();
}

void ImportBookDialog::showPluginPage() {
    const QString id = pluginFormat();
    if (!id.isEmpty() && !m_pluginPages.contains(id)) {
        // Made once, when the format is first chosen; none when the plugin has no options
        QWidget* page = newPluginPage(id, m_tabs);
        if (page != nullptr) {
            const QScopedValueRollback<bool> filling(m_filling, true);  // the new tab does not
                                                                        // read the files again
            m_tabs->addTab(page, pluginFormatName(id));
        }
        m_pluginPages.insert(id, page);
    }
    for (auto it = m_pluginPages.cbegin(); it != m_pluginPages.cend(); ++it) {
        if (it.value() != nullptr) {
            m_tabs->setTabVisible(m_tabs->indexOf(it.value()), it.key() == id);
        }
    }
}

}  // namespace kalahari::gui::dialogs
