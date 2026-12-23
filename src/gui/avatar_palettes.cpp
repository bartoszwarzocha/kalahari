// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file avatar_palettes.cpp
/// @brief The palettes of the portraits of parts and the names of their colors

#include "kalahari/gui/avatar.h"

#include "kalahari/core/settings_manager.h"
#include "kalahari/core/settings_schema.h"

#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>

#include <nlohmann/json_fwd.hpp>

#include <array>
#include <string>

namespace kalahari::gui {

namespace {

/// A text with its comment for the translators, as QT_TRANSLATE_NOOP3 gives it
struct Text {
    const char* source;
    const char* comment;
};

/// A palette and its name
struct PaletteName {
    const char* name;
    Text title;
};

/// The palettes, in order
constexpr std::array PALETTES = {
    PaletteName{.name = "skin",
                .title = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "Skin", "palette")},
    PaletteName{.name = "skinOther",
                .title = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "Skin, Not Natural",
                                            "palette")},
    PaletteName{.name = "eyes",
                .title = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "Eyes", "palette")},
    PaletteName{.name = "eyesOther",
                .title = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "Eyes, Not Natural",
                                            "palette")},
    PaletteName{.name = "hair",
                .title = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "Hair", "palette")},
    PaletteName{.name = "hairOther",
                .title = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "Hair, Not Natural",
                                            "palette")},
    PaletteName{.name = "clothes",
                .title = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "Clothes", "palette")},
};

/// No text
constexpr Text NONE{.source = nullptr, .comment = nullptr};

/// A color of the program and its name
struct ColorName {
    const char* palette;  ///< The palette of the program it is in: "skinOther"
    int index;            ///< Its place in that palette
    Text name;            ///< Its name, for the clothes before a word of the form "m"
    Text feminine;        ///< For the clothes: before a word of the form "f"
    Text plural;          ///< For the clothes: before a word of the form "pl"
};

/// The names of the colors of the palettes of the program ("cards.portraitPalettes" in the
/// schema of the settings), by their places there, for the description of the look. The skin has a
/// name of its own ("fair skin"); the colors of the eyes and of the hair are words before
/// "eyes" and "hair", those of the clothes before the name of the clothes, in its form.
constexpr std::array COLOR_NAMES = {
    ColorName{.palette = "skin", .index = 0,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "very fair skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skin", .index = 1,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "fair skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skin", .index = 2,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "peach skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skin", .index = 3,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "olive skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skin", .index = 4,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "tanned skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skin", .index = 5,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "brown skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skin", .index = 6,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "dark skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skin", .index = 7,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "very dark skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skinOther", .index = 0,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "greenish skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skinOther", .index = 1,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "bluish skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skinOther", .index = 2,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "ashen skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "skinOther", .index = 3,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "lilac skin", "skin"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyes", .index = 0,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "brown", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyes", .index = 1,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "dark brown", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyes", .index = 2,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "hazel", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyes", .index = 3,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "green", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyes", .index = 4,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "blue", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyes", .index = 5,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "grey", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyes", .index = 6,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "amber", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyesOther", .index = 0,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "violet", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyesOther", .index = 1,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "red", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "eyesOther", .index = 2,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "silver", "eyes"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 0,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "black", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 1,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "dark brown", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 2,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "brown", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 3,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "auburn", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 4,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "red", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 5,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "dark blond", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 6,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "light blond", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 7,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "platinum", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 8,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "grey", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hair", .index = 9,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "white", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hairOther", .index = 0,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "blue", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hairOther", .index = 1,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "pink", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hairOther", .index = 2,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "green", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "hairOther", .index = 3,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "purple", "hair"),
              .feminine = NONE, .plural = NONE},
    ColorName{.palette = "clothes", .index = 0,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "navy",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "navy",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "navy",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 1,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "grey",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "grey",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "grey",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 2,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "black",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "black",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "black",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 3,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "maroon",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "maroon",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "maroon",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 4,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "green",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "green",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "green",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 5,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "brown",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "brown",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "brown",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 6,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "beige",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "beige",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "beige",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 7,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "white",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "white",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "white",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 8,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "mustard",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "mustard",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "mustard",
                                 "clothes, form pl")},
    ColorName{.palette = "clothes", .index = 9,
              .name = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "light blue",
                                 "clothes, form m"),
              .feminine = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "light blue",
                                 "clothes, form f"),
              .plural = QT_TRANSLATE_NOOP3("kalahari::gui::AvatarPalettes", "light blue",
                                 "clothes, form pl")},
};

/// The text of @p text in the language of the program; empty for none
QString translated(const Text& text) {
    return text.source == nullptr ? QString()
                                  : QCoreApplication::translate("kalahari::gui::AvatarPalettes",
                                                                text.source, text.comment);
}

/// The name of color @p index of palette @p palette of the program; nullptr: none
const ColorName* colorNameAt(const QString& palette, qsizetype index) {
    for (const ColorName& each : COLOR_NAMES) {
        if (palette == QLatin1String(each.palette) && index == each.index) {
            return &each;
        }
    }
    return nullptr;
}

/// The valid colors of @p json, as "#rrggbb"
QStringList colorsOf(const QJsonValue& json) {
    QStringList colors;
    for (const auto& each : json.toArray()) {
        if (QColor::isValidColorName(each.toString())) {
            colors << QColor(each.toString()).name();
        }
    }
    return colors;
}

/// @p json as a QJsonObject; empty when it is not an object
QJsonObject objectOf(const nlohmann::json& json) {
    if (!json.is_object()) {
        return {};
    }
    return QJsonDocument::fromJson(QByteArray::fromStdString(json.dump())).object();
}

}  // namespace

QStringList AvatarPalettes::names() {
    QStringList names;
    for (const PaletteName& each : PALETTES) {
        names << QLatin1String(each.name);
    }
    return names;
}

QString AvatarPalettes::title(const QString& name) {
    for (const PaletteName& each : PALETTES) {
        if (name == QLatin1String(each.name)) {
            return translated(each.title);
        }
    }
    return name;
}

AvatarPalettes AvatarPalettes::defaults() {
    AvatarPalettes palettes;
    if (const nlohmann::json* listed = core::settings_schema::defaultValue(SETTING)) {
        palettes.m_palettes = objectOf(*listed);
    }
    return palettes;
}

AvatarPalettes AvatarPalettes::current() {
    return fromSetting(
        core::SettingsManager::getInstance().get<nlohmann::json>(SETTING, nlohmann::json()));
}

AvatarPalettes AvatarPalettes::fromSetting(const nlohmann::json& value) {
    const AvatarPalettes fallback = defaults();
    const QJsonObject stored = objectOf(value);
    AvatarPalettes palettes;
    for (const QString& name : names()) {
        const QStringList colors = colorsOf(stored.value(name));
        palettes.setColors(name, colors.isEmpty() ? fallback.colors(name) : colors);
    }
    return palettes;
}

nlohmann::json AvatarPalettes::toSetting() const {
    const QByteArray json = QJsonDocument(m_palettes).toJson(QJsonDocument::Compact);
    return nlohmann::json::parse(json.toStdString());
}

void AvatarPalettes::save() const {
    core::SettingsManager::getInstance().set<nlohmann::json>(SETTING, toSetting());
}

QStringList AvatarPalettes::colors(const QString& name) const {
    return colorsOf(m_palettes.value(name));
}

void AvatarPalettes::setColors(const QString& name, const QStringList& colors) {
    m_palettes.insert(name, QJsonArray::fromStringList(colors));
}

QString AvatarPalettes::colorName(const QString& name, const QString& color,
                                  const QString& form) {
    // The color in the palette of the program, or in the one of the colors that are not
    // natural that goes with it
    const QString other = QStringLiteral("Other");
    const QString natural = name.endsWith(other) ? name.chopped(other.size()) : name;
    static const AvatarPalettes program = defaults();
    const QString wanted = QColor(color).name();
    QString palette = natural;
    qsizetype index = program.colors(natural).indexOf(wanted);
    if (index < 0) {
        palette = natural + other;
        index = program.colors(palette).indexOf(wanted);
    }
    const ColorName* found = colorNameAt(palette, index);
    if (found == nullptr) {
        return {};
    }
    if (form == QLatin1String("f")) {
        return translated(found->feminine);
    }
    return form == QLatin1String("pl") ? translated(found->plural) : translated(found->name);
}

}  // namespace kalahari::gui
