// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_handler.cpp
/// @brief Clipboard operations implementation (OpenSpec #00042 Phase 4.13-4.16): the
///        clipboard's data of text copied in Kalahari, and the looks of KML for other
///        programs the conversions share
///
/// The paste operations are in clipboard_paste.cpp, the reading of other programs' HTML in
/// clipboard_html_notes.cpp and clipboard_pasted_*.cpp, the HTML of KML in
/// clipboard_kml_html.cpp and its plain text in clipboard_kml_text.cpp.

#include <kalahari/editor/clipboard_handler.h>

#include "kalahari/editor/detail/clipboard_internal.h"
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/typographic_characters.h>

#include <QChar>
#include <QLatin1String>
#include <QMimeData>
#include <QString>

#include <memory>
#include <string>

namespace kalahari::editor {

// =============================================================================
// Scene breaks, lines and page breaks for other programs
// =============================================================================

/// @brief The text of a scene break of a look ("asterisks", "asterism", "fleuron", "line",
///        "blank"; the asterisks for any other)
QString clipboard::sceneBreakText(const QString& style)
{
    if (style == QStringLiteral("asterism")) {
        return QString(core::ASTERISM);
    }
    if (style == QStringLiteral("fleuron")) {
        return QString(core::FLEURON);
    }
    if (style == QStringLiteral("line")) {
        return QString(3, core::BOX_LINE);  // a short line
    }
    if (style == QStringLiteral("blank")) {
        return QString();
    }
    return QStringLiteral("* * *");
}

// =============================================================================
// Format Conversion
// =============================================================================

PasteMode ClipboardHandler::pasteModeFromId(const QString& id)
{
    if (id == QLatin1String(PASTE_MODE_SOURCE)) {
        return PasteMode::Source;
    }
    if (id == QLatin1String(PASTE_MODE_TEXT)) {
        return PasteMode::Text;
    }
    return PasteMode::Merge;
}

QString ClipboardHandler::sceneBreakStyle()
{
    return QString::fromStdString(core::SettingsManager::getInstance().get<std::string>(
        "editor.sceneBreak.style", std::string("asterisks")));
}

QString ClipboardHandler::htmlDocument(const QString& fragment)
{
    return QStringLiteral("<html><head><meta charset=\"utf-8\"></head><body>"
                          "<!--StartFragment-->") +
           fragment + QStringLiteral("<!--EndFragment--></body></html>");
}

std::unique_ptr<QMimeData> ClipboardHandler::mimeDataOf(const QString& kml, const ListMarks* marks,
                                                        const QString& imagesFolder)
{
    auto mimeData = std::make_unique<QMimeData>();
    mimeData->setText(kmlToText(kml, QString(), marks));
    mimeData->setHtml(htmlDocument(kmlToHtml(kml, QString(), marks, imagesFolder)));
    mimeData->setData(QString::fromLatin1(MIME_KML), kml.toUtf8());
    if (!imagesFolder.isEmpty() && kml.contains(QStringLiteral("<img"))) {
        mimeData->setData(QString::fromLatin1(MIME_IMAGES_FOLDER), imagesFolder.toUtf8());
    }
    return mimeData;
}

}  // namespace kalahari::editor
