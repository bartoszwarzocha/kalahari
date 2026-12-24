// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file settings_window.cpp
/// @brief The Settings window of a book window as the writer uses it, and the settings the
///        program keeps

#include "kalahari_tests/program/settings_window.h"

#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/window_views.h"

#include <kalahari/core/settings_manager.h>
#include <kalahari/core/settings_schema.h>
#include <kalahari/gui/settings/settings_page.h>
#include <kalahari/gui/settings_dialog.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json_fwd.hpp>

#include <QMetaObject>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::test {

namespace {

/// The settings of @p value under @p key, each of its objects opened to its values
void flatten(const std::string& key, const nlohmann::json& value,
             std::map<std::string, nlohmann::json>& into) {
    std::vector<std::pair<std::string, const nlohmann::json*>> waiting{{key, &value}};
    while (!waiting.empty()) {
        auto [name, inner] = std::move(waiting.back());
        waiting.pop_back();
        if (!inner->is_object() || inner->empty()) {
            into[name] = *inner;
            continue;
        }
        for (const auto& [part, setting] : inner->items()) {
            std::string settingKey = name;
            if (!settingKey.empty()) {
                settingKey += '.';
            }
            settingKey += part;
            waiting.emplace_back(std::move(settingKey), &setting);
        }
    }
}

/// The name of the page of @p item: the items it is under, then its own text
QString pageOf(const QTreeWidgetItem& item) {
    QStringList names{item.text(0)};
    for (const QTreeWidgetItem* parent = item.parent(); parent != nullptr;
         parent = parent->parent()) {
        names.prepend(parent->text(0));
    }
    return names.join(QStringLiteral(" / "));
}

}  // namespace

StoredSettings StoredSettings::inProgram() {
    // The program writes all its settings in the file
    REQUIRE(core::SettingsManager::getInstance().save());
    return inFile();
}

void StoredSettings::readAgain() {
    auto& settings = core::SettingsManager::getInstance();
    REQUIRE(settings.save());
    REQUIRE(settings.load());
}

StoredSettings StoredSettings::inFile() {
    StoredSettings settings;
    for (const auto& [key, value] : core::settings_schema::defaults()) {
        flatten(key, value, settings.m_values);
    }
    std::ifstream file(core::SettingsManager::getInstance().getSettingsFilePath());
    if (file) {
        flatten(std::string(), nlohmann::json::parse(file), settings.m_values);
    }
    return settings;
}

QStringList StoredSettings::changedIn(const StoredSettings& other) const {
    QStringList keys;
    std::map<std::string, nlohmann::json> both = m_values;
    both.insert(other.m_values.cbegin(), other.m_values.cend());
    for (const auto& [key, value] : both) {
        const auto mine = m_values.find(key);
        const auto theirs = other.m_values.find(key);
        if (mine == m_values.cend() || theirs == other.m_values.cend() ||
            mine->second != theirs->second) {
            keys << QString::fromStdString(key);
        }
    }
    return keys;
}

bool StoredSettings::has(const QString& key) const {
    return m_values.contains(key.toStdString());
}

QString StoredSettings::valueOf(const QString& key) const {
    const auto value = m_values.find(key.toStdString());
    return value == m_values.cend() ? QString() : QString::fromStdString(value->second.dump());
}

SettingsWindow::SettingsWindow(gui::SettingsDialog& window) : m_window(&window) {
    for (QTreeWidget* tree : window.findChildren<QTreeWidget*>()) {
        auto* pages = tree->parentWidget()->findChild<QStackedWidget*>(
            QString(), Qt::FindDirectChildrenOnly);
        if (pages != nullptr) {
            m_tree = tree;
            m_pages = pages;
            break;
        }
    }
    REQUIRE(m_tree != nullptr);
}

QStringList SettingsWindow::pages() const {
    QStringList pages;
    for (QTreeWidgetItemIterator each(m_tree); *each != nullptr; ++each) {
        if ((*each)->childCount() == 0) {
            pages << pageOf(**each);
        }
    }
    return pages;
}

void SettingsWindow::showPage(const QString& page) {
    QTreeWidgetItem* item = itemOf(page);
    REQUIRE(item != nullptr);
    m_tree->setCurrentItem(item);
    layOutNow();
    const auto* options = qobject_cast<gui::SettingsPage*>(&this->page());
    if (options != nullptr && options->advancedSettingsButton() != nullptr &&
        !options->advancedSettings()->isVisible()) {
        options->advancedSettingsButton()->click();
        layOutNow();
    }
}

QWidget& SettingsWindow::page() const {
    // A page of options scrolls; a page of options to come is a text
    auto* area = qobject_cast<QScrollArea*>(m_pages->currentWidget());
    return area != nullptr ? *area->widget() : *m_pages->currentWidget();
}

void SettingsWindow::focusPages() {
    focus(*m_tree);
    layOutNow();
}

bool SettingsWindow::changed() const {
    return m_window->hasChanges();
}

QStringList SettingsWindow::apply() {
    QStringList told;
    const QMetaObject::Connection listening = QObject::connect(
        m_window, &gui::SettingsDialog::settingsApplied,
        [&told](const QStringList& keys) { told << keys; });
    m_window->applyButton()->click();
    QObject::disconnect(listening);
    layOutNow();
    return told;
}

QTreeWidgetItem* SettingsWindow::itemOf(const QString& page) const {
    for (QTreeWidgetItemIterator each(m_tree); *each != nullptr; ++each) {
        if (pageOf(**each) == page) {
            return *each;
        }
    }
    return nullptr;
}

}  // namespace kalahari::test
