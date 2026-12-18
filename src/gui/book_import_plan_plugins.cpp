// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_plan_plugins.cpp
/// @brief The formats of the plugins that import files, and the document of the texts a
///        plugin read from a file

#include "kalahari/core/extension_points.h"
#include "kalahari/core/logger.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/detail/book_import_plan_internal.h"

#include <QFileInfo>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// The ids of the program's own formats, which the formats of the plugins cannot take
constexpr std::array OWN_FORMATS{QLatin1String("docx"), QLatin1String("markdown"),
                                 QLatin1String("text"), QLatin1String("scrivener")};

/// The deepest level of a heading
constexpr int DEEPEST_HEADING = 9;

/// The key of a style of Markdown for a heading a level lower; another style's key as it is
QString lowerStyle(const QString& key) {
    const int level = editor::headingLevelOf(key);
    return level > 0 ? editor::headingStyleId(level + 1) : key;
}

/// The blocks of a document added after another one, with those in the cells of their tables:
/// their headings a level lower, their notes, images, annotations and lists after those of the
/// other document
void lowerBlocks(std::vector<editor::ImportBlock>& blocks, const editor::ImportOffsets& offsets) {
    editor::changeImportBlocks(blocks, [&offsets](editor::ImportBlock& block) {
        if (block.headingLevel > 0) {
            block.headingLevel = std::min(block.headingLevel + 1, DEEPEST_HEADING);
        }
        block.style = lowerStyle(block.style);
        editor::shiftImportBlock(block, offsets);
    });
}

/// Add @p text after what @p document has, its headings a level lower; @p paragraphs counts
/// the paragraphs of each style
void appendLower(editor::ImportDocument& document, editor::ImportDocument text,
                 QHash<QString, int>& paragraphs) {
    const editor::ImportOffsets offsets = editor::importOffsetsOf(document);
    lowerBlocks(text.blocks, offsets);
    std::ranges::move(text.blocks, std::back_inserter(document.blocks));
    for (editor::ImportNote& note : text.notes) {
        lowerBlocks(note.paragraphs, offsets);
        document.notes.push_back(std::move(note));
    }
    std::ranges::move(text.images, std::back_inserter(document.images));
    std::ranges::move(text.annotations, std::back_inserter(document.annotations));
    std::ranges::move(text.lists, std::back_inserter(document.lists));
    for (const editor::ImportStyle& style : text.styles) {
        paragraphs[lowerStyle(style.key)] += style.paragraphs;
    }
    for (const auto& [omission, count] : text.omissions.asKeyValueRange()) {
        document.omissions[omission] += count;
    }
}

/// The formats of @p importer; none when it fails to say them
std::vector<core::ImportFormatInfo> formatsOf(core::IImporter& importer) {
    try {
        return importer.getFormats();
    } catch (const std::exception& error) {
        core::Logger::getInstance().error("Import: the formats of the plugin {}: {}",
                                          importer.getPluginId(), error.what());
        return {};
    }
}

/// The format of a plugin as @p info says it: its id and name trimmed, its extensions in lower
/// case with one dot each
PluginImportFormat formatOf(const core::ImportFormatInfo& info) {
    PluginImportFormat format;
    format.id = QString::fromStdString(info.id).trimmed();
    format.name = QString::fromStdString(info.name).trimmed();
    for (const std::string& each : info.extensions) {
        QString extension = QString::fromStdString(each).trimmed().toLower();
        while (extension.startsWith(QLatin1Char('.'))) {
            extension.remove(0, 1);
        }
        if (!extension.isEmpty()) {
            format.extensions << QLatin1Char('.') + extension;
        }
    }
    format.extensions.removeDuplicates();
    return format;
}

}  // namespace

std::vector<PluginImportFormat> pluginImportFormats() {
    std::vector<PluginImportFormat> formats;
    QStringList taken;
    for (const QLatin1String own : OWN_FORMATS) {
        taken << own;
    }
    for (const auto& importer :
         core::ExtensionPointRegistry::getInstance().getPluginsOfType<core::IImporter>()) {
        for (const core::ImportFormatInfo& info : formatsOf(*importer)) {
            PluginImportFormat format = formatOf(info);
            if (format.id.isEmpty() || format.name.isEmpty() || format.extensions.isEmpty() ||
                taken.contains(format.id)) {
                continue;
            }
            taken << format.id;
            format.pluginId = QString::fromStdString(importer->getPluginId());
            formats.push_back(std::move(format));
        }
    }
    return formats;
}

std::shared_ptr<core::IImporter> importerOf(const QString& id) {
    for (const PluginImportFormat& each : pluginImportFormats()) {
        if (each.id == id) {
            return core::ExtensionPointRegistry::getInstance().getPluginAs<core::IImporter>(
                each.pluginId.toStdString());
        }
    }
    return nullptr;
}

editor::ImportDocument pluginDocument(const std::vector<core::ImportTextInfo>& texts,
                                      const QString& folder, const QString& fileTitle) {
    editor::ImportDocument document;
    QHash<QString, int> paragraphs;
    for (size_t i = 0; i < texts.size(); ++i) {
        const QString title = QString::fromStdString(texts[i].title).simplified();
        // The title as a heading of the first level; the first text without one is the text
        // before the titles
        if (!title.isEmpty() || i > 0) {
            editor::ImportBlock heading;
            heading.style = editor::headingStyleId(1);
            heading.headingLevel = 1;
            editor::ImportRun run;
            run.text = title.isEmpty() ? fileTitle : title;
            heading.runs.push_back(std::move(run));
            ++paragraphs[heading.style];
            document.blocks.push_back(std::move(heading));
        }
        appendLower(document,
                    editor::readMarkdown(QString::fromStdString(texts[i].markdown), folder),
                    paragraphs);
    }
    document.styles = editor::markdownStyles(paragraphs);
    return document;
}

namespace import_plan {

bool readPluginFile(const QString& path, const QString& plugin, editor::ImportDocument* document,
                    editor::ImportProblem* problem) {
    const std::shared_ptr<core::IImporter> importer = importerOf(plugin);
    if (!importer) {
        problem->kind = editor::ImportProblem::Kind::Plugin;
        problem->detail = QStringLiteral("%1: no plugin reads the format %2").arg(path, plugin);
        return false;
    }
    std::vector<core::ImportTextInfo> texts;
    try {
        texts = importer->importDocument(plugin.toStdString(), path.toStdString());
    } catch (const std::exception& error) {
        problem->kind = editor::ImportProblem::Kind::Plugin;
        problem->detail = QStringLiteral("%1: %2").arg(path, QString::fromUtf8(error.what()));
        return false;
    }
    const QFileInfo info(path);
    *document = pluginDocument(texts, info.absolutePath(), info.completeBaseName());
    return true;
}

}  // namespace import_plan

}  // namespace kalahari::gui
