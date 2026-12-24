// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file caption_settings.cpp
/// @brief The settings of new images and of the captions of new books

#include "kalahari/gui/caption_settings.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/text_captions.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/editor/text_tables.h"

#include <nlohmann/json_fwd.hpp>

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>


namespace kalahari::gui {

namespace {

/// The alignment of a new image by the setting @p value: "left", "right", anything else centered
Qt::Alignment imageAlignmentOfSetting(const std::string& value) {
    if (value == "left") {
        return Qt::AlignLeft;
    }
    if (value == "right") {
        return Qt::AlignRight;
    }
    return Qt::AlignHCenter;
}

}  // namespace

// Each label is a literal in its own translate() call, so that lupdate finds it
QStringList defaultCaptionLabels() {
    //: A label of captions. In Polish: Rysunek
    QStringList labels{QCoreApplication::translate("CaptionSettings", "Figure")};
    //: A label of captions. In Polish: Fotografia
    labels << QCoreApplication::translate("CaptionSettings", "Photo");
    //: A label of captions. In Polish: Ilustracja
    labels << QCoreApplication::translate("CaptionSettings", "Illustration");
    //: A label of captions. In Polish: Mapa
    labels << QCoreApplication::translate("CaptionSettings", "Map");
    //: A label of captions. In Polish: Schemat
    labels << QCoreApplication::translate("CaptionSettings", "Diagram");
    labels << defaultTableCaptionLabel();
    return labels;
}

QString defaultTableCaptionLabel() {
    //: A label of captions, of the captions of tables. In Polish: Tabela
    return QCoreApplication::translate("CaptionSettings", "Table");
}

QStringList settingsCaptionLabels() {
    const auto stored = core::SettingsManager::getInstance().get<nlohmann::json>(
        CAPTION_LABELS_KEY, nlohmann::json::array());
    QStringList labels;
    if (stored.is_array()) {
        for (const nlohmann::json& item : stored) {
            if (!item.is_string()) {
                continue;
            }
            const QString label = editor::normalizedLabel(QString::fromStdString(item.get<std::string>()));
            if (!label.isEmpty() && !labels.contains(label)) {
                labels << label;
            }
        }
    }
    return labels.isEmpty() ? defaultCaptionLabels() : labels;
}

core::BookCaptions settingsBookCaptions() {
    const auto& settings = core::SettingsManager::getInstance();
    core::BookCaptions captions;
    captions.labels = settingsCaptionLabels();
    editor::CaptionNumbering numbering;
    numbering.format = editor::numberFormatOfName(
        QString::fromStdString(settings.get<std::string>(CAPTION_FORMAT_KEY)));
    numbering.withChapter = settings.get<bool>(CAPTION_WITH_CHAPTER_KEY);
    numbering.perChapter = numbering.withChapter;
    for (const QString& label : captions.labels) {
        captions.numbering << bookNumberingOf(label, numbering);
    }
    captions.reference = editor::referenceShowsName(editor::referenceShowsOfName(
        QString::fromStdString(settings.get<std::string>(CAPTION_REFERENCE_KEY))));
    return captions;
}

core::BookCaptions currentBookCaptions(const core::ProjectManager& book) {
    if (const std::optional<core::BookCaptions> own = book.bookCaptions()) {
        return *own;
    }
    return settingsBookCaptions();
}

editor::CaptionNumbering numberingOf(const core::CaptionLabelNumbering& numbering) {
    editor::CaptionNumbering result;
    result.format = editor::numberFormatOfName(numbering.format);
    result.perChapter = numbering.perChapter;
    result.withChapter = numbering.withChapter;
    result.separator = numbering.separator;
    return editor::normalizedNumbering(result);
}

core::CaptionLabelNumbering bookNumberingOf(const QString& label,
                                            const editor::CaptionNumbering& numbering) {
    const editor::CaptionNumbering normal = editor::normalizedNumbering(numbering);
    core::CaptionLabelNumbering result;
    result.label = label;
    result.format = editor::numberFormatName(normal.format);
    result.perChapter = normal.perChapter;
    result.withChapter = normal.withChapter;
    result.separator = normal.separator;
    return result;
}

QHash<QString, editor::CaptionNumbering> numberingsOf(const core::BookCaptions& captions) {
    QHash<QString, editor::CaptionNumbering> numberings;
    for (const core::CaptionLabelNumbering& numbering : captions.numbering) {
        numberings.insert(numbering.label, numberingOf(numbering));
    }
    return numberings;
}

editor::ReferenceShows referenceShowsOf(const core::BookCaptions& captions) {
    return editor::referenceShowsOfName(captions.reference);
}

editor::BookEditor::NewImageOptions settingsNewImageOptions() {
    const auto& settings = core::SettingsManager::getInstance();
    editor::BookEditor::NewImageOptions options;
    options.alignment = imageAlignmentOfSetting(settings.get<std::string>(IMAGE_ALIGNMENT_KEY));
    const int width = settings.get<int>(IMAGE_WIDTH_KEY);
    options.widthPercent = width > 0 && width <= IMAGE_MAX_WIDTH_PERCENT ? width : 0;
    options.wrap = imageWrapOfSetting(settings.get<std::string>(IMAGE_LAYOUT_KEY));
    const auto space = [&settings](const char* key, double fallback) {
        const auto points = settings.get<double>(key);
        return std::isfinite(points) ? std::clamp(points, 0.0, editor::MAX_IMAGE_SPACE) : fallback;
    };
    options.spaceAbove = space(IMAGE_SPACE_ABOVE_KEY, editor::DEFAULT_IMAGE_SPACE_ABOVE);
    options.spaceBelow = space(IMAGE_SPACE_BELOW_KEY, editor::DEFAULT_IMAGE_SPACE_BELOW);
    options.spaceBeside = space(IMAGE_SPACE_BESIDE_KEY, editor::DEFAULT_IMAGE_SPACE_BESIDE);
    if (settings.get<bool>(IMAGE_CAPTION_KEY)) {
        const QString label = editor::normalizedLabel(
            QString::fromStdString(settings.get<std::string>(IMAGE_CAPTION_LABEL_KEY)));
        options.captionLabel = label.isEmpty() ? settingsCaptionLabels().constFirst() : label;
    }
    if (settings.get<bool>(IMAGE_DOWNSCALE_KEY)) {
        options.maxDpi =
            std::clamp(settings.get<int>(IMAGE_MAX_DPI_KEY), IMAGE_MIN_MAX_DPI, IMAGE_MAX_MAX_DPI);
    }
    return options;
}

editor::BookEditor::NewTableOptions settingsNewTableOptions() {
    const auto& settings = core::SettingsManager::getInstance();
    const auto space = [&settings](const char* key, double fallback) {
        const auto points = settings.get<double>(key);
        return std::isfinite(points) ? std::clamp(points, 0.0, editor::MAX_TABLE_SPACE) : fallback;
    };
    editor::BookEditor::NewTableOptions options;
    options.spaceAbove = space(TABLE_SPACE_ABOVE_KEY, editor::DEFAULT_TABLE_SPACE_ABOVE);
    options.spaceBelow = space(TABLE_SPACE_BELOW_KEY, editor::DEFAULT_TABLE_SPACE_BELOW);
    return options;
}

bool settingsTableCaptionAbove() {
    return core::SettingsManager::getInstance().get<std::string>(TABLE_CAPTION_POSITION_KEY) !=
           "below";
}

std::vector<std::pair<editor::ImageWrap, QString>> imageWrapChoices() {
    using editor::ImageWrap;
    return {
        //: How the text flows around an image (Image Properties, Settings > Editor > Images):
        //: none. In Polish: W tekście, we własnym akapicie
        {ImageWrap::Inline, QCoreApplication::translate(
                                "CaptionSettings", "In the text, in a paragraph of its own")},
        //: In Polish: Obraz z lewej, tekst obok
        {ImageWrap::SquareLeft,
         QCoreApplication::translate("CaptionSettings", "Image on the left, text beside it")},
        //: In Polish: Obraz z prawej, tekst obok
        {ImageWrap::SquareRight,
         QCoreApplication::translate("CaptionSettings", "Image on the right, text beside it")},
        //: In Polish: Tekst nad i pod obrazem
        {ImageWrap::TopBottom,
         QCoreApplication::translate("CaptionSettings", "Text above and below the image")}};
}

std::string imageWrapSetting(editor::ImageWrap wrap) {
    switch (wrap) {
    case editor::ImageWrap::SquareLeft:
        return "left";
    case editor::ImageWrap::SquareRight:
        return "right";
    case editor::ImageWrap::TopBottom:
        return "topBottom";
    case editor::ImageWrap::Inline:
        break;
    }
    return "inline";
}

editor::ImageWrap imageWrapOfSetting(const std::string& value) {
    for (const editor::ImageWrap wrap :
         {editor::ImageWrap::SquareLeft, editor::ImageWrap::SquareRight,
          editor::ImageWrap::TopBottom}) {
        if (value == imageWrapSetting(wrap)) {
            return wrap;
        }
    }
    return editor::ImageWrap::Inline;
}

}  // namespace kalahari::gui
