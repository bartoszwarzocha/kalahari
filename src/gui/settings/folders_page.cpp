// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file folders_page.cpp
/// @brief Settings page: Files > Folders
///
/// The folders of the books and of the archives are kept empty while they are the default
/// ones, so that they follow the Documents folder. The windows choosing files start in them
/// until they remember the folder used last (ProgramFolders). The backups of the database of
/// a book are made when it is closed (core::ProjectManager::closeProject()).

#include "kalahari/core/backup_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/settings/settings_pages.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/utils/program_folders.h"
#include "kalahari/gui/widgets/folder_field.h"

#include <nlohmann/json_fwd.hpp>

#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>

#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

using json = nlohmann::json;

namespace {

/// @brief The fewest characters the list of the place of the backups shows
constexpr int MIN_CHOICE_CHARACTERS = 14;

constexpr int MAX_BACKUP_COUNT = 100;  ///< The most backups of each book the writer can keep

}  // namespace

FoldersPage::FoldersPage(QWidget* parent)
    : SettingsPage(parent)
{
    QFormLayout* books = addGroup(tr("Books"));
    addFolder(books, tr("Books folder:"), ProgramFolders::BOOKS_SETTING,
              ProgramFolders::defaultBooksFolder(), tr("Choose the Folder of the Books"));
    addNote(books, tr("The New Book window suggests this folder for a new book, and the Open "
                      "Book window and the window choosing where an imported book goes open in "
                      "it. Later each of them starts in the folder chosen in it last, until this "
                      "setting changes."));

    QFormLayout* archives = addGroup(tr("Archives"));
    addFolder(archives, tr("Archives folder:"), ProgramFolders::ARCHIVES_SETTING,
              ProgramFolders::defaultArchivesFolder(), tr("Choose the Folder of the Archives"));
    addNote(archives, tr("The windows exporting a book and choosing an archive to import open "
                         "in this folder. Later each of them starts in the folder chosen in it "
                         "last, until this setting changes."));

    QFormLayout* backups = addGroup(tr("Database Backups"));
    //: In Polish: Kopie:
    m_backupPlace = addChoice(
        backups, tr("Backups:"),
        {{.text = tr("In the .backups folder of each book"), .value = false, .note = QString()},
         //: In Polish: We wspólnym folderze wszystkich książek
         {.text = tr("In one folder for all books"), .value = true, .note = QString()}},
        std::string());
    m_backupPlace->setObjectName(QStringLiteral("backupsPlace"));
    // Its longest choice does not widen the page in the narrowest window, also where the
    // style draws the lists wider (macOS)
    m_backupPlace->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_backupPlace->setMinimumContentsLength(MIN_CHOICE_CHARACTERS);

    m_backupFolder = new FolderField();
    m_backupFolder->setObjectName(QStringLiteral("backupFolder"));
    m_backupFolder->setDefaultFolder(ProgramFolders::defaultBackupsFolder());
    m_backupFolder->setChooseTitle(tr("Choose the Folder of the Backups"));
    m_backupFolder->lineEdit()->setAccessibleName(tr("Folder of the backups of all books"));
    // Under the choice it belongs to, in line with it
    backups->addRow(QString(), m_backupFolder);
    const auto syncFolder = [this]() {
        m_backupFolder->setEnabled(m_backupPlace->currentData().toBool());
    };
    connect(m_backupPlace, &QComboBox::currentIndexChanged, this, syncFolder);

    // One setting: empty for the folder of each book, else the common folder
    auto& settings = core::SettingsManager::getInstance();
    Binding backupFolder;
    backupFolder.key = []() { return std::string(core::BackupManager::FOLDER_SETTING); };
    backupFolder.stored = [&settings]() {
        return json(settings.get<std::string>(core::BackupManager::FOLDER_SETTING));
    };
    backupFolder.shown = [this]() {
        return json(m_backupPlace->currentData().toBool() ? m_backupFolder->folder().toStdString()
                                                          : std::string());
    };
    backupFolder.show = [this](const json& value) {
        const QString folder = ProgramFolders::cleanPath(
            QString::fromStdString(value.is_string() ? value.get<std::string>() : std::string()));
        m_backupPlace->setCurrentIndex(folder.isEmpty() ? 0 : 1);
        m_backupFolder->setFolder(folder.isEmpty() ? m_backupFolder->defaultFolder() : folder);
        m_backupFolder->setEnabled(!folder.isEmpty());
    };
    backupFolder.store = [&settings](const json& value) {
        settings.set<json>(core::BackupManager::FOLDER_SETTING, value);
    };
    m_folders.push_back({.field = m_backupFolder, .binding = &bindCustom(std::move(backupFolder))});

    auto* count = new QSpinBox();
    count->setObjectName(QStringLiteral("backupCount"));
    count->setRange(1, MAX_BACKUP_COUNT);
    count->setToolTip(tr("How many of the newest backups of each book Kalahari keeps; it "
                         "deletes the older ones"));
    addField(backups, tr("Copies to keep:"), count, core::BackupManager::COUNT_SETTING);
    addNote(backups, tr("When a book is closed, Kalahari copies its database (project.db) and "
                        "keeps the given number of the newest copies. In the common folder each "
                        "book has a folder of its own. The copies made before a change stay "
                        "where they are."));

    pageLayout()->addStretch();
}

void FoldersPage::addFolder(QFormLayout* form, const QString& label, const char* key,
                            const QString& defaultFolder, const QString& chooseTitle) {
    auto* field = new FolderField();
    field->setObjectName(QString::fromLatin1(key));
    field->setDefaultFolder(defaultFolder);
    field->setChooseTitle(chooseTitle);
    auto* labelWidget = new QLabel(label);
    setLabelOf(labelWidget, field->lineEdit());  // the label lies outside the field
    // The path gets the whole width of the page, under its label
    form->addRow(labelWidget);
    form->addRow(field);

    // The default folder is kept as an empty setting, which follows the Documents folder
    auto& settings = core::SettingsManager::getInstance();
    Binding binding;
    binding.key = [key]() { return std::string(key); };
    binding.stored = [&settings, key]() { return json(settings.get<std::string>(key)); };
    binding.shown = [field]() {
        const QString folder = field->folder();
        return json(ProgramFolders::samePath(folder, field->defaultFolder())
                        ? std::string()
                        : folder.toStdString());
    };
    binding.show = [field](const json& value) {
        const QString folder =
            QString::fromStdString(value.is_string() ? value.get<std::string>() : std::string());
        field->setFolder(folder.trimmed().isEmpty() ? field->defaultFolder() : folder);
    };
    binding.store = [&settings, key](const json& value) { settings.set<json>(key, value); };
    m_folders.push_back({.field = field, .binding = &bindCustom(std::move(binding))});
}

std::vector<std::string> FoldersPage::apply() {
    std::vector<std::string> written = SettingsPage::apply();
    for (const std::string& key : written) {
        ProgramFolders::forgetFolders(key);
    }
    return written;
}

SettingsPage::Problem FoldersPage::problem() const {
    for (const CheckedFolder& checked : m_folders) {
        // A folder that was not changed keeps its place, also on a drive that is not connected
        if (!checked.field->isEnabled() || !bindingChanged(*checked.binding)) {
            continue;
        }
        const QString reason = checked.field->problem();
        if (!reason.isEmpty()) {
            return {.text = tr("The folder '%1' cannot be used. %2")
                        .arg(QDir::toNativeSeparators(checked.field->folder()), reason),
                    .field = checked.field->lineEdit()};
        }
    }
    return {};
}

} // namespace kalahari::gui
