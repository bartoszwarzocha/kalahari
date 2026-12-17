// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file shortcuts_page_files.cpp
/// @brief Settings > Keyboard Shortcuts: Import and Export – the keys the user changed, in a
///        file for another computer

#include "kalahari/core/logger.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/settings/shortcuts_page.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/shortcut_settings.h"

#include <nlohmann/json.hpp>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QSaveFile>

#include <map>
#include <optional>
#include <string>

namespace kalahari::gui {

namespace {

constexpr qint64 MAX_FILE_SIZE = qint64{1024} * 1024;  ///< A file of shortcuts is far smaller
constexpr int SKIPPED_SHOWN = 8;  ///< The skipped keys of an import named one by one

/// What an import says: how many shortcuts it read from the file, which it skipped and why
QString importSummary(const QString& file, int read, const QStringList& skipped) {
    QString text = ShortcutsPage::tr("Read %n shortcut(s) from the file %1.", nullptr, read)
                       .arg(file.toHtmlEscaped());
    if (!skipped.isEmpty()) {
        QStringList shown;
        for (const QString& line : skipped.mid(0, SKIPPED_SHOWN)) {
            shown.append(line.toHtmlEscaped());
        }
        if (skipped.size() > SKIPPED_SHOWN) {
            shown.append(ShortcutsPage::tr("and %n more", nullptr,
                                           static_cast<int>(skipped.size()) - SKIPPED_SHOWN));
        }
        text += QLatin1Char(' ') +
                ShortcutsPage::tr("Skipped %n: %1.", nullptr, static_cast<int>(skipped.size()))
                    .arg(shown.join(QStringLiteral("; ")));
    }
    return text + QLatin1Char(' ') + ShortcutsPage::tr("Apply or OK will save the changes.");
}

}  // namespace

bool ShortcutsPage::exportShortcuts(const QString& path) {
    hideMessage();
    const QString name = QDir::toNativeSeparators(path);
    const QByteArray contents = QByteArray::fromStdString(shortcutsFile(m_custom).dump(2) + "\n");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() ||
        !file.commit()) {
        core::Logger::getInstance().warn("Keyboard shortcuts: could not export to {}: {}",
                                         path.toStdString(), file.errorString().toStdString());
        showMessage(MessageKind::Error,
                    tr("The shortcuts could not be saved to %1: %2")
                        .arg(name.toHtmlEscaped(), file.errorString().toHtmlEscaped()));
        return false;
    }
    const int count = static_cast<int>(m_custom.size());
    core::Logger::getInstance().info("Keyboard shortcuts: {} exported to {}", count,
                                     path.toStdString());
    showMessage(MessageKind::Information,
                tr("Saved %n changed shortcut(s) to the file %1.", nullptr, count)
                    .arg(name.toHtmlEscaped()));
    return true;
}

bool ShortcutsPage::importShortcuts(const QString& path) {
    hideMessage();
    const QString name = QDir::toNativeSeparators(path);
    const QString notShortcuts =
        tr("%1 is not a file of Kalahari keyboard shortcuts.").arg(name.toHtmlEscaped());

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        showMessage(MessageKind::Error,
                    tr("%1 could not be read: %2")
                        .arg(name.toHtmlEscaped(), file.errorString().toHtmlEscaped()));
        return false;
    }
    if (file.size() > MAX_FILE_SIZE) {
        showMessage(MessageKind::Error, notShortcuts);
        return false;
    }
    const QByteArray contents = file.readAll();
    const nlohmann::json json = nlohmann::json::parse(contents.constBegin(), contents.constEnd(),
                                                      nullptr, false);
    const std::optional<nlohmann::json> object = json.is_discarded() ? std::nullopt
                                                                     : shortcutsOfFile(json);
    if (!object) {
        showMessage(MessageKind::Error, notShortcuts);
        return false;
    }

    // Every key as if it was pressed here, but without questions: what cannot be is skipped,
    // each with why in a few words
    QStringList unreadable;
    const CommandRegistry::ShortcutMap fromFile = shortcutsFromJson(*object, &unreadable);
    QStringList skipped;
    for (const QString& id : unreadable) {
        skipped.append(tr("“%1” (the keys cannot be read)").arg(labelOf(id.toStdString())));
    }
    const CommandRegistry::ShortcutMap imported = importable(fromFile, skipped);
    m_custom = withoutDefaults(imported);
    refresh();

    const auto read = static_cast<int>(imported.size());
    core::Logger::getInstance().info("Keyboard shortcuts: {} imported from {}, {} skipped", read,
                                     path.toStdString(), skipped.size());
    showMessage(MessageKind::Information, importSummary(name, read, skipped));
    return true;
}

CommandRegistry::ShortcutMap ShortcutsPage::importable(const CommandRegistry::ShortcutMap& fromFile,
                                                       QStringList& skipped) const {
    CommandRegistry::ShortcutMap imported;
    std::map<KeyboardShortcut, std::string> owners;
    for (const auto& [id, keys] : fromFile) {
        if (entryById(id) == nullptr) {
            skipped.append(
                tr("“%1” (Kalahari has no such command)").arg(QString::fromStdString(id)));
            continue;
        }
        if (keys.isEmpty()) {
            imported[id] = keys;
            continue;
        }
        const KeyCheck check = m_rules.check(keys.toKeyCombination(), id);
        if (check.result == KeyCheck::Result::Refused) {
            skipped.append(tr("%1 for “%2” (%3)")
                               .arg(ShortcutRules::shortcutText(keys), labelOf(id), check.brief));
            continue;
        }
        if (const auto [owner, first] = owners.emplace(keys, id); !first) {
            skipped.append(
                tr("%1 for “%2” (the file gives it to “%3” too)")
                    .arg(ShortcutRules::shortcutText(keys), labelOf(id), labelOf(owner->second)));
            continue;
        }
        imported[id] = keys;
    }
    return imported;
}

void ShortcutsPage::chooseExportFile() {
    hideMessage();
    if (m_custom.empty()) {
        showMessage(MessageKind::Information,
                    tr("There are no changed shortcuts: the file would be empty. Change a "
                       "shortcut, then export it."));
        return;
    }
    const QString suggested =
        QDir(QDir::homePath()).filePath(tr("kalahari-shortcuts") + QStringLiteral(".json"));
    QString path = QFileDialog::getSaveFileName(this, tr("Export Keyboard Shortcuts"), suggested,
                                                tr("Keyboard shortcuts (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".json");
    }
    exportShortcuts(path);
}

void ShortcutsPage::chooseImportFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import Keyboard Shortcuts"), QDir::homePath(),
        tr("Keyboard shortcuts (*.json)") + QStringLiteral(";;") + tr("All files (*)"));
    if (!path.isEmpty()) {
        importShortcuts(path);
    }
}

}  // namespace kalahari::gui
