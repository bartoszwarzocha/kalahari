// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file avatar_words.cpp
/// @brief The look of a portrait of parts in words, for the field Appearance of a card

#include "kalahari/gui/avatar.h"

#include <QJsonArray>
#include <QJsonValue>

#include <array>

namespace kalahari::gui {

namespace {

/// A text with its comment for the translators, as QT_TRANSLATE_NOOP3 gives it
struct Text {
    const char* source;
    const char* comment;
};

/// A value of a part and its words in the description
struct Words {
    const char* key;
    const char* value;
    Text words;
};

/// The words of the values in the description of the look; a hairstyle has "%1" where the
/// color of the hair goes
constexpr std::array WORDS = {
    Words{.key = "face",
          .value = "oval",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "oval face", "look")},
    Words{.key = "face",
          .value = "round",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "round face", "look")},
    Words{.key = "face",
          .value = "square",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "square face", "look")},
    Words{.key = "face",
          .value = "long",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "long face", "look")},
    Words{.key = "face",
          .value = "heart",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "heart-shaped face", "look")},
    Words{.key = "eyes",
          .value = "round",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "round",
                                      "look: the shape of the eyes")},
    Words{.key = "eyes",
          .value = "almond",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "almond-shaped",
                                      "look: the shape of the eyes")},
    Words{.key = "eyes",
          .value = "narrow",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "narrow",
                                      "look: the shape of the eyes")},
    Words{.key = "eyes",
          .value = "big",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "big",
                                      "look: the shape of the eyes")},
    Words{.key = "lashes",
          .value = "long",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "long lashes", "look")},
    Words{.key = "brows",
          .value = "arched",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "arched brows", "look")},
    Words{.key = "brows",
          .value = "thick",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "thick brows", "look")},
    Words{.key = "nose",
          .value = "small",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "small nose", "look")},
    Words{.key = "nose",
          .value = "straight",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "straight nose", "look")},
    Words{.key = "nose",
          .value = "aquiline",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "aquiline nose", "look")},
    Words{.key = "nose",
          .value = "wide",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "wide nose", "look")},
    Words{.key = "hair",
          .value = "short",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "short %1 hair",
                                      "look; %1: the color of the hair")},
    Words{.key = "hair",
          .value = "fringe",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "short %1 hair with a fringe",
                                      "look; %1: the color of the hair")},
    Words{.key = "hair",
          .value = "shoulder",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "shoulder-length %1 hair",
                                      "look; %1: the color of the hair")},
    Words{.key = "hair",
          .value = "long",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "long %1 hair",
                                      "look; %1: the color of the hair")},
    Words{.key = "hair",
          .value = "bun",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "%1 hair in a bun",
                                      "look; %1: the color of the hair")},
    Words{.key = "hair",
          .value = "curly",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "curly %1 hair",
                                      "look; %1: the color of the hair")},
    Words{.key = "hair",
          .value = "bald",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "bald head", "look")},
    Words{.key = "beard",
          .value = "stubble",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "stubble", "look")},
    Words{.key = "beard",
          .value = "beard",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "beard", "look")},
    Words{.key = "beard",
          .value = "moustache",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "moustache", "look")},
    Words{.key = "beard",
          .value = "full",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "beard and moustache", "look")},
    Words{.key = "glasses",
          .value = "round",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "round wire-rimmed glasses", "look")},
    Words{.key = "glasses",
          .value = "rectangular",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "rectangular glasses", "look")},
    Words{.key = "glasses",
          .value = "dark",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "dark glasses", "look")},
    Words{.key = "glasses",
          .value = "monocle",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "a monocle", "look")},
    Words{.key = "hat",
          .value = "hat",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "a hat", "look")},
    Words{.key = "hat",
          .value = "hood",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "a hood", "look")},
    Words{.key = "hat",
          .value = "diadem",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "a diadem", "look")},
    Words{.key = "extras",
          .value = "freckles",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "freckles", "look")},
    Words{.key = "extras",
          .value = "blush",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "rosy cheeks", "look")},
    Words{.key = "extras",
          .value = "mole",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "a mole on the cheek", "look")},
    Words{.key = "extras",
          .value = "scar",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "a scar on the cheek", "look")},
    Words{.key = "extras",
          .value = "earrings",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "earrings", "look")},
    Words{.key = "extras",
          .value = "eyePatch",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "an eye patch", "look")},
    Words{.key = "age",
          .value = "middle",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "wrinkles around the eyes", "look")},
    Words{.key = "age",
          .value = "old",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "deep wrinkles", "look")},
    Words{.key = "height",
          .value = "short",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "short", "look: height")},
    Words{.key = "height",
          .value = "medium",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "of medium height", "look: height")},
    Words{.key = "height",
          .value = "tall",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "tall", "look: height")},
    Words{.key = "build",
          .value = "slim",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "slim build", "look")},
    Words{.key = "build",
          .value = "average",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "average build", "look")},
    Words{.key = "build",
          .value = "strong",
          .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "strong build", "look")},
};

/// Clothes, their words and the form of the word a color before them takes
struct Clothes {
    const char* key;
    const char* value;
    Text words;
    Text form;  ///< "m", "f" or "pl", as the language has them (AvatarPalettes::colorName())
};

/// The clothes in the description of the look
constexpr std::array CLOTHES = {
    Clothes{.key = "clothes",
            .value = "shirt",
            .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "shirt", "look"),
            .form = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "m",
                                       "the form of the color before 'shirt': m, f or pl")},
    Clothes{.key = "clothes",
            .value = "sweater",
            .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "sweater", "look"),
            .form = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "m",
                                       "the form of the color before 'sweater': m, f or pl")},
    Clothes{.key = "clothes",
            .value = "coat",
            .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "coat", "look"),
            .form = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "m",
                                       "the form of the color before 'coat': m, f or pl")},
    Clothes{.key = "clothes",
            .value = "robe",
            .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "robe", "look"),
            .form = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "m",
                                       "the form of the color before 'robe': m, f or pl")},
    Clothes{.key = "clothes",
            .value = "dress",
            .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "dress", "look"),
            .form = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "m",
                                       "the form of the color before 'dress': m, f or pl")},
    Clothes{.key = "bottom",
            .value = "trousers",
            .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "trousers", "look"),
            .form = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "pl",
                                       "the form of the color before 'trousers': m, f or pl")},
    Clothes{.key = "bottom",
            .value = "skirt",
            .words = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "skirt", "look"),
            .form = QT_TRANSLATE_NOOP3("kalahari::gui::Avatar", "m",
                                       "the form of the color before 'skirt': m, f or pl")},
};

/// The clothes @p value of part @p key; nullptr: none
const Clothes* clothesAt(QLatin1String key, const QString& value) {
    for (const Clothes& each : CLOTHES) {
        if (key == QLatin1String(each.key) && value == QLatin1String(each.value)) {
            return &each;
        }
    }
    return nullptr;
}

/// The text of @p text in the language of the program
QString translated(const Text& text) {
    return QCoreApplication::translate("kalahari::gui::Avatar", text.source, text.comment);
}

/// The words of value @p value of part @p key; empty when it has none
QString wordsOf(const QString& key, const QString& value) {
    for (const Words& each : WORDS) {
        if (key == QLatin1String(each.key) && value == QLatin1String(each.value)) {
            return translated(each.words);
        }
    }
    return {};
}

/// The words of the part @p key of @p avatar; empty when it has none
QString wordsOf(const QJsonObject& avatar, const char* key) {
    return wordsOf(QLatin1String(key), avatar.value(QLatin1String(key)).toString());
}

/// @p text with its first letter a capital one
QString capitalized(const QString& text) {
    return text.isEmpty() ? text : text.front().toUpper() + text.mid(1);
}

/// The eyes of @p avatar in words: their shape and their color
QString eyesOf(const QJsonObject& avatar) {
    const QString shape = wordsOf(avatar, "eyes");
    if (shape.isEmpty()) {
        return {};
    }
    const QString color = AvatarPalettes::colorName(
        QStringLiteral("eyes"), avatar.value(QLatin1String("eyeColor")).toString());
    return color.isEmpty() ? Avatar::tr("%1 eyes", "look; %1: their shape").arg(shape)
                           : Avatar::tr("%1 %2 eyes", "look; %1: their shape, %2: their color")
                                 .arg(shape, color);
}

/// The hair of @p avatar in words, with its color
QString hairOf(const QJsonObject& avatar) {
    QString words = wordsOf(avatar, "hair");
    if (!words.contains(QLatin1String("%1"))) {
        return words;
    }
    const QString color = AvatarPalettes::colorName(
        QStringLiteral("hair"), avatar.value(QLatin1String("hairColor")).toString());
    return words.arg(color).simplified();
}

/// The clothes @p key of @p avatar in words with their color @p colorKey; empty for others
QString clothesOf(const QJsonObject& avatar, const char* key, const char* colorKey) {
    const QString value = avatar.value(QLatin1String(key)).toString();
    if (QLatin1String(key) == QLatin1String("clothes") && value == QLatin1String("armor")) {
        return Avatar::tr("armor", "look");
    }
    const Clothes* found = clothesAt(QLatin1String(key), value);
    if (found == nullptr) {
        return {};
    }
    const QString color = AvatarPalettes::colorName(
        QStringLiteral("clothes"), avatar.value(QLatin1String(colorKey)).toString(),
        translated(found->form));
    return color.isEmpty() ? translated(found->words)
                           : Avatar::tr("%1 %2", "look; %1: the color of clothes, %2: them")
                                 .arg(color, translated(found->words));
}

/// The face of @p avatar in words: its shape, the skin, the eyes, the hair and what is on it
QStringList faceOf(const QJsonObject& avatar) {
    QStringList words = {
        wordsOf(avatar, "face"),
        AvatarPalettes::colorName(QStringLiteral("skin"),
                                  avatar.value(QLatin1String("skin")).toString()),
        eyesOf(avatar),
        wordsOf(avatar, "lashes"),
        wordsOf(avatar, "brows"),
        wordsOf(avatar, "nose"),
        hairOf(avatar),
        wordsOf(avatar, "beard"),
        wordsOf(avatar, "glasses"),
        wordsOf(avatar, "hat"),
    };
    for (const auto& extra : avatar.value(QLatin1String("extras")).toArray()) {
        words << wordsOf(QStringLiteral("extras"), extra.toString());
    }
    words << wordsOf(avatar, "age");
    words.removeAll(QString());
    return words;
}

}  // namespace

QString Avatar::described(const QJsonObject& avatar, bool full) {
    QStringList sentences;
    if (const QStringList face = faceOf(avatar); !face.isEmpty()) {
        sentences << capitalized(face.join(QStringLiteral(", "))) + QLatin1Char('.');
    }
    QStringList clothes = {clothesOf(avatar, "clothes", "clothesColor")};
    const QString garment = avatar.value(QLatin1String("clothes")).toString();
    const bool longGarment = garment == QLatin1String("robe") || garment == QLatin1String("dress");
    if (full && !longGarment) {
        clothes << clothesOf(avatar, "bottom", "bottomColor");
    }
    clothes.removeAll(QString());
    if (!clothes.isEmpty()) {
        sentences << tr("Clothes: %1.", "look").arg(clothes.join(QStringLiteral(", ")));
    }
    if (full) {
        QStringList body = {wordsOf(avatar, "height"), wordsOf(avatar, "build")};
        body.removeAll(QString());
        if (!body.isEmpty()) {
            sentences << capitalized(body.join(QStringLiteral(", "))) + QLatin1Char('.');
        }
    }
    return sentences.join(QLatin1Char(' '));
}

}  // namespace kalahari::gui
