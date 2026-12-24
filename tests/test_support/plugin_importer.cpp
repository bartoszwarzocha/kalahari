// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file plugin_importer.cpp
/// @brief An importer of a plugin the tests register

#include "kalahari_tests/test_support/plugin_importer.h"

#include <kalahari/core/extension_points.h>

#include <QCheckBox>
#include <QLatin1StringView>
#include <QObject>
#include <QString>
#include <QWidget>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace kalahari::test {

std::string ScreenplayImporter::getPluginId() const {
    return "test.screenplay-importer";
}

std::string ScreenplayImporter::getVersion() const {
    return "1.0.0";
}

std::vector<core::ImportFormatInfo> ScreenplayImporter::getFormats() const {
    // The screenplays by the name of their format, Fountain, the same in every language: the
    // texts of a plugin are its own to translate (project_docs/09_i18n.md, Plugin Translations)
    return {
        {.id = "screenplay", .name = "Fountain", .extensions = {"fountain", ".SPMD"}},
        {.id = "markdown", .name = "Another Markdown", .extensions = {"md"}},  // the program's own
        {.id = "bare", .name = "No extension", .extensions = {}},
        {.id = "", .name = "No id", .extensions = {"x"}}};
}

QWidget* ScreenplayImporter::createOptionsPage(const std::string& format, QWidget* parent) {
    if (format != "screenplay") {
        return nullptr;
    }
    auto* page = new QWidget(parent);
    m_scenes = new QCheckBox(QStringLiteral("Each &scene as a text"), page);
    m_scenes->setChecked(true);
    // The window deletes the page; the importer forgets its check box with it
    QObject::connect(page, &QObject::destroyed, [this] { m_scenes = nullptr; });
    return page;
}

std::vector<core::ImportTextInfo> ScreenplayImporter::importDocument(
    const std::string& /*format*/, const std::string& filepath) {
    ++m_reads;
    if (QString::fromStdString(filepath).endsWith(QLatin1StringView("broken.fountain"))) {
        throw std::runtime_error("line 3: no scene heading");
    }
    if (m_scenes != nullptr && !m_scenes->isChecked()) {
        return {{.title = "", .markdown = "Szklane miasto"},
                {.title = "Cały scenariusz", .markdown = "Anna czyta list.\n\nWiatr nad pustynią."}};
    }
    return {{.title = "", .markdown = "Szklane miasto"},
            {.title = "INT. DOM – NOC", .markdown = "Anna *czyta* list."},
            {.title = "EXT. PUSTYNIA – DZIEŃ", .markdown = "Wiatr nad pustynią."}};
}

RegisteredImporter::RegisteredImporter() : importer(std::make_shared<ScreenplayImporter>()) {
    core::ExtensionPointRegistry::getInstance().registerPlugin(importer);
}

RegisteredImporter::~RegisteredImporter() {
    core::ExtensionPointRegistry::getInstance().unregisterPlugin(importer->getPluginId());
}

}  // namespace kalahari::test
