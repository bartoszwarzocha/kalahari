// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_files.cpp
/// @brief NavigatorPanel: the files outside the book and those that no element has

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"
#include "kalahari/gui/utils/file_location.h"

#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QLineEdit>
#include <QPalette>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <utility>

namespace kalahari::gui {

using navigator::ICON_ROLE;
using navigator::ID_ROLE;
using navigator::TITLE_ROLE;
using navigator::TYPE_ROLE;
using navigator::typeOf;

namespace {

/// Icon of a new file outside the book that has no file yet, as its tab shows it
constexpr QLatin1String NEW_FILE_ICON("template.chapter");

/// The name of a file outside the book in the tree, with "*" while it has unsaved changes
/// (@p modified)
QString fileText(const QString& name, bool modified) {
    return modified ? QLatin1Char('*') + name : name;
}

}  // namespace

void NavigatorPanel::setUnassignedFiles(const QList<core::UnassignedFile>& files,
                                        const QString& projectFolder) {
    // Open when it gets more files: those of the elements just deleted from the book
    const bool more = files.size() > m_unassignedCount;
    const bool expanded = more || (m_unassignedItem != nullptr ? m_unassignedItem->isExpanded()
                                                                : m_unassignedExpanded);
    delete m_unassignedItem;
    m_unassignedItem = nullptr;
    m_unassignedCount = static_cast<int>(files.size());
    m_projectFolder = projectFolder;

    QTreeWidgetItem* rootItem =
        m_treeWidget->topLevelItemCount() > 0 ? m_treeWidget->topLevelItem(0) : nullptr;
    if (files.isEmpty() || rootItem == nullptr || typeOf(rootItem) != QLatin1String("document")) {
        m_unassignedExpanded = true;  // The next files show at once
        return;
    }

    // At the end of the project, after the Workshop: the files can be of the book or of the
    // Workshop; not dragged, and nothing is dropped on it
    m_unassignedItem = new QTreeWidgetItem(rootItem);
    //: The item of the Navigator with the chapter files that no element of the book has; %1:
    //: their number. In Polish: Pliki bez przydziału (%1)
    m_unassignedItem->setText(0, tr("Unassigned Files (%1)").arg(files.size()));
    m_unassignedItem->setData(0, ID_ROLE, QString());
    m_unassignedItem->setData(0, TYPE_ROLE, QStringLiteral("unassigned_files"));
    //: In Polish: Pliki tekstów w folderach książki i Warsztatu, które nie należą do żadnego
    //: elementu
    m_unassignedItem->setToolTip(
        0, tr("Chapter files in the folders of the book and of the Workshop that no element "
              "has"));
    m_unassignedItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);

    const QDir project(projectFolder);
    for (const core::UnassignedFile& file : files) {
        auto* item = new QTreeWidgetItem(m_unassignedItem);
        const QString name = QFileInfo(file.file).fileName();
        //: A file of "Unassigned Files": %1 the title of its text, %2 the name of the file
        item->setText(0, file.title.isEmpty() ? name : tr("%1 – %2").arg(file.title, name));
        item->setData(0, ID_ROLE, file.file);
        item->setData(0, TYPE_ROLE, QStringLiteral("unassigned_file"));
        item->setData(0, TITLE_ROLE, file.title);
        item->setToolTip(0,
                         QDir::toNativeSeparators(QDir::cleanPath(project.filePath(file.file))));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }
    updateUnassignedLook();
    m_unassignedItem->setExpanded(expanded);

    // A filter of the tree applies to the new items too
    if (!m_searchEdit->text().isEmpty() || m_currentFilterType != FilterType::All) {
        filterTree(m_searchEdit->text());
    }
}

void NavigatorPanel::updateUnassignedLook() {
    if (m_unassignedItem == nullptr) {
        return;
    }
    // Grey and italic, as what is not in the book; their icons are grey (itemIcon())
    const QColor grey = core::ThemeManager::getInstance()
                            .getCurrentTheme()
                            .palette.toQPalette()
                            .color(QPalette::PlaceholderText);
    QFont italic = m_treeWidget->font();
    italic.setItalic(true);
    QList<QTreeWidgetItem*> items{m_unassignedItem};
    for (int i = 0; i < m_unassignedItem->childCount(); ++i) {
        items << m_unassignedItem->child(i);
    }
    for (QTreeWidgetItem* item : std::as_const(items)) {
        item->setForeground(0, grey);
        item->setFont(0, italic);
    }
    refreshItemIcons(m_unassignedItem);
}

void NavigatorPanel::showInFileManager(const QString& path) {
    if (!showInFolder(path)) {
        dialogs::MessageDialog::warning(
            this, tr("Show in Folder"),
            tr("The file manager of the system could not show:\n%1")
                .arg(QDir::toNativeSeparators(path)));
    }
}

void NavigatorPanel::ensureOtherFilesSection() {
    if (m_otherFilesItem != nullptr) {
        return;
    }
    // A node of its own after the project, if one is open: the files do not belong to it;
    // not dragged, and nothing is dropped on it
    m_otherFilesItem = new QTreeWidgetItem(m_treeWidget);
    //: The item of the Navigator with the files open beside the book, which are not in it.
    //: In Polish: Pliki spoza książki
    m_otherFilesItem->setText(0, tr("Files Outside the Book"));
    m_otherFilesItem->setData(0, ID_ROLE, QString());
    m_otherFilesItem->setData(0, TYPE_ROLE, QStringLiteral("other_files"));
    m_otherFilesItem->setIcon(0, core::ArtProvider::getInstance().getIcon(
                                     getIconIdForType(QStringLiteral("other_files")),
                                     core::IconContext::TreeView));
    m_otherFilesItem->setExpanded(true);
    m_otherFilesItem->setFlags(m_otherFilesItem->flags() & ~Qt::ItemIsDragEnabled &
                               ~Qt::ItemIsDropEnabled);
}

void NavigatorPanel::addStandaloneFile(const QString& path) {
    if (m_standaloneFiles.contains(path)) {
        return;
    }
    ensureOtherFilesSection();

    // The file, with "*" while it has unsaved changes; its id is its path. A new file that has
    // no file yet has the name and the icon of its tab.
    const bool newFile = m_newFileNames.contains(path);
    const QString name = newFile ? m_newFileNames.value(path) : QFileInfo(path).fileName();
    auto* fileItem = new QTreeWidgetItem(m_otherFilesItem);
    fileItem->setText(0, fileText(name, m_modifiedFiles.contains(path)));
    fileItem->setData(0, ID_ROLE, path);
    fileItem->setData(0, TYPE_ROLE, QStringLiteral("standalone_file"));
    //: The tooltip of a new file in the Navigator, which has no file yet. In Polish: Nowy plik –
    //: jeszcze niezapisany
    fileItem->setToolTip(0, newFile ? tr("New file – not saved yet") : path);
    const QString iconId = newFile ? QString(NEW_FILE_ICON) : getIconIdForFile(path);
    if (newFile) {
        fileItem->setData(0, ICON_ROLE, iconId);
    }
    fileItem->setIcon(0,
                      core::ArtProvider::getInstance().getIcon(iconId, core::IconContext::TreeView));
    // Not dragged, and nothing is dropped on it
    fileItem->setFlags(fileItem->flags() & ~Qt::ItemIsDragEnabled & ~Qt::ItemIsDropEnabled);
    m_standaloneFiles.insert(path, fileItem);
}

void NavigatorPanel::addNewFile(const QString& key, const QString& name) {
    m_newFileNames.insert(key, name);
    addStandaloneFile(key);
}

void NavigatorPanel::removeStandaloneFile(const QString& path) {
    const auto it = m_standaloneFiles.find(path);
    if (it == m_standaloneFiles.end()) {
        return;
    }
    // The file's changes are no longer shown; "Files Outside the Book" goes with the last one
    delete it.value();
    m_standaloneFiles.erase(it);
    m_modifiedFiles.remove(path);
    m_newFileNames.remove(path);
    if (m_standaloneFiles.isEmpty()) {
        delete std::exchange(m_otherFilesItem, nullptr);
    }
}

void NavigatorPanel::clearStandaloneFiles() {
    m_standaloneFiles.clear();
    m_modifiedFiles.clear();
    m_newFileNames.clear();
    delete std::exchange(m_otherFilesItem, nullptr);
}

bool NavigatorPanel::hasStandaloneFiles() const {
    return !m_standaloneFiles.isEmpty();
}

void NavigatorPanel::setFileModified(const QString& path, bool isModified) {
    if (path.isEmpty()) {
        return;  // No file: the list names a new file by its key
    }
    if (isModified) {
        m_modifiedFiles.insert(path);
    } else {
        m_modifiedFiles.remove(path);
    }
    if (QTreeWidgetItem* item = m_standaloneFiles.value(path)) {
        const QString name =
            m_newFileNames.contains(path) ? m_newFileNames.value(path) : QFileInfo(path).fileName();
        item->setText(0, fileText(name, isModified));
    }
}

}  // namespace kalahari::gui
