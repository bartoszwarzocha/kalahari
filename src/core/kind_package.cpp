// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kind_package.cpp
/// @brief What a package of book types says of a kind of elements: reading its object in
/// "kinds"

#include "kalahari/core/kind_package.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/card_package.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/package_json.h"
#include "kalahari/core/page_start.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>

#include <algorithm>
#include <optional>

namespace kalahari::core::kind_package {

namespace {

using package_json::addProblem;
using package_json::checkKeys;
using package_json::checkPackageFile;
using package_json::isIdentifier;
using package_json::isLanguageCode;
using package_json::isWholeNumber;
using package_json::readIcon;
using package_json::readIdList;
using package_json::readText;

/// The forms of the name of a kind in one language, @p given: {"gender": "neuter",
/// "singular": "opowiadanie", "genitive": "opowiadania"...}
KindWords readForms(const QJsonObject& given, const QString& languageField,
                    QStringList& problems) {
    KindWords forms;
    for (auto it = given.constBegin(); it != given.constEnd(); ++it) {
        const QString formField = languageField + QLatin1Char('.') + it.key();
        const QString text = it.value().toString();
        if (it.key() == QLatin1String("gender")) {
            if (!it.value().isString() || !KindWords::genderFromName(text, forms.gender)) {
                addProblem(problems, formField,
                           QStringLiteral("must be \"masculine\", \"feminine\", "
                                          "\"neuter\" or \"plural\""));
            }
        } else if (!KindWords::formNames().contains(it.key())) {
            addProblem(problems, languageField,
                       QStringLiteral("unknown form '%1'; the forms are %2")
                           .arg(it.key(), KindWords::formNames().join(QStringLiteral(", "))));
        } else if (!it.value().isString() || text.trimmed().isEmpty()) {
            addProblem(problems, formField, QStringLiteral("must be a text that is not empty"));
        } else if (text.contains(QRegularExpression(QStringLiteral("[{}%]")))) {
            // The forms go into sentences with markers and numbered arguments
            addProblem(problems, formField, QStringLiteral("must not have {, } or %"));
        } else {
            forms.forms.insert(it.key(), text);
        }
    }
    return forms;
}

/// The forms of the name of a kind by language: {"pl": {"gender": "neuter", "singular":
/// "opowiadanie", "genitive": "opowiadania"...}}
QMap<QString, KindWords> readWords(const QJsonValue& value, const QString& field,
                                   QStringList& problems) {
    QMap<QString, KindWords> words;
    if (value.isUndefined()) {
        return words;
    }
    if (!value.isObject()) {
        addProblem(problems, field,
                   QStringLiteral("must be forms of the name by language, e.g. "
                                  "{\"en\": {\"singular\": \"story\", ...}}"));
        return words;
    }
    const QJsonObject object = value.toObject();
    for (auto language = object.constBegin(); language != object.constEnd(); ++language) {
        const QString languageField = field + QLatin1Char('.') + language.key();
        if (!isLanguageCode(language.key())) {
            addProblem(problems, field,
                       QStringLiteral("'%1' is not a language code such as \"en\" or \"pt_BR\"")
                           .arg(language.key()));
        } else if (!language.value().isObject()) {
            addProblem(problems, languageField,
                       QStringLiteral("must be forms of the name, e.g. {\"singular\": \"story\", "
                                      "\"plural\": \"stories\"}"));
        } else {
            words.insert(language.key(),
                         readForms(language.value().toObject(), languageField, problems));
        }
    }
    return words;
}

/// The form of a kind: "form", "text", "group" or "window"
void readForm(const QJsonObject& object, const QString& field, ElementKind& kind,
              QStringList& problems) {
    const QString form = object.value(QStringLiteral("form")).toString();
    if (form == QLatin1String("text")) {
        kind.form = ElementForm::Text;
    } else if (form == QLatin1String("group")) {
        kind.form = ElementForm::Group;
    } else if (form == QLatin1String("window")) {
        kind.form = ElementForm::Window;
    } else {
        addProblem(problems, field + QStringLiteral(".form"),
                   QStringLiteral("must be \"text\", \"group\" or \"window\""));
    }
}

/// The names of a kind: "name", "plural", "words" (readWords()) and "icon"
void readNames(const QJsonObject& object, const QString& field, ElementKind& kind,
               QStringList& problems) {
    kind.name = readText(object.value(QStringLiteral("name")), field + QStringLiteral(".name"),
                         true, problems);
    kind.plural = readText(object.value(QStringLiteral("plural")),
                           field + QStringLiteral(".plural"), true, problems);
    kind.words = readWords(object.value(QStringLiteral("words")), field + QStringLiteral(".words"),
                           problems);
    kind.icon = readIcon(object.value(QStringLiteral("icon")), field + QStringLiteral(".icon"),
                         problems);
}

/// Where the elements of a kind can be: "places", at least one place of the book or a group
/// kind; a group kind only in the main part or inside other groups
void readPlaces(const QJsonObject& object, const QString& field, ElementKind& kind,
                QStringList& problems) {
    const QString placesField = field + QStringLiteral(".places");
    const QJsonValue places = object.value(QStringLiteral("places"));
    kind.places = readIdList(places, placesField, isIdentifier,
                             QStringLiteral("place or group kind"), true, problems);
    if (places.isUndefined() || (places.isArray() && places.toArray().isEmpty())) {
        addProblem(problems, placesField,
                   QStringLiteral("must list where the kind can be: front, main, back, "
                                  "workshop or groups it can be inside"));
    }
    if (kind.form != ElementForm::Group) {
        return;
    }
    for (const QString& place : kind.places) {
        const auto bookPlace = bookPlaceFromName(place);
        if (bookPlace && *bookPlace != BookPlace::Main) {
            addProblem(problems, placesField,
                       QStringLiteral("a group can only be in the main part or inside "
                                      "another group, not in '%1'")
                           .arg(place));
        }
    }
}

/// How many elements of a kind a book can have: "limit", at least 1
void readLimit(const QJsonObject& object, const QString& field, ElementKind& kind,
               QStringList& problems) {
    const QJsonValue limit = object.value(QStringLiteral("limit"));
    if (limit.isUndefined()) {
        return;
    }
    if (!isWholeNumber(limit) || limit.toDouble() < 1) {
        addProblem(problems, field + QStringLiteral(".limit"),
                   QStringLiteral("must be a whole number of at least 1"));
    } else {
        kind.limit = limit.toInt();
    }
}

/// The title of a new element of a kind, "title", and how "%n" in it is numbered,
/// "numbering": "arabic" or "roman" ("%n" in every language or in none)
void readTitle(const QJsonObject& object, const QString& field, ElementKind& kind,
               QStringList& problems) {
    kind.title = readText(object.value(QStringLiteral("title")), field + QStringLiteral(".title"),
                          false, problems);
    const auto numbered = std::count_if(
        kind.title.values.cbegin(), kind.title.values.cend(),
        [](const QString& title) { return title.contains(QStringLiteral("%n")); });
    if (numbered > 0 && numbered < kind.title.values.size()) {
        addProblem(problems, field + QStringLiteral(".title"),
                   QStringLiteral("\"%n\" must be in the title in every language or in none"));
    }

    const QJsonValue numbering = object.value(QStringLiteral("numbering"));
    if (numbering.isUndefined()) {
        return;
    }
    if (numbering.toString() == QLatin1String("arabic")) {
        kind.numbering = TitleNumbering::Arabic;
    } else if (numbering.toString() == QLatin1String("roman")) {
        kind.numbering = TitleNumbering::Roman;
    } else {
        addProblem(problems, field + QStringLiteral(".numbering"),
                   QStringLiteral("must be \"arabic\" or \"roman\""));
    }
    if (numbered == 0) {
        addProblem(problems, field + QStringLiteral(".numbering"),
                   QStringLiteral("needs \"%n\" in the title"));
    }
}

/// The chapter file a new element of a text kind starts from: "template", a .kchapter file of
/// the package in @p directory
void readTemplate(const QJsonObject& object, const QString& field, const QString& directory,
                  ElementKind& kind, QStringList& problems) {
    const QJsonValue templateFile = object.value(QStringLiteral("template"));
    if (templateFile.isUndefined()) {
        return;
    }
    if (kind.form != ElementForm::Text) {
        addProblem(problems, field + QStringLiteral(".template"),
                   QStringLiteral("only a text kind has a template"));
    } else if (checkPackageFile(directory, templateFile, QStringLiteral(".kchapter"),
                                field + QStringLiteral(".template"), problems)) {
        kind.templateFile = templateFile.toString();
    }
}

/// Where the elements of a kind of the main part go: "position", "start" or "end"
void readPosition(const QJsonObject& object, const QString& field, ElementKind& kind,
                  QStringList& problems) {
    const QJsonValue position = object.value(QStringLiteral("position"));
    if (position.isUndefined()) {
        return;
    }
    if (position.toString() == QLatin1String("start")) {
        kind.position = KindPosition::Start;
    } else if (position.toString() == QLatin1String("end")) {
        kind.position = KindPosition::End;
    } else {
        addProblem(problems, field + QStringLiteral(".position"),
                   QStringLiteral("must be \"start\" or \"end\""));
    }
    if (!kind.places.contains(QStringLiteral("main"))) {
        addProblem(problems, field + QStringLiteral(".position"),
                   QStringLiteral("only a kind of the main part has a position"));
    }
}

/// Where the elements of a kind start: "first", whether one opens its section (the title page
/// opens its section; a prologue opens the story after it), and "firstPage", the page of a
/// printed book a text, a part's title or the table of contents starts on (PageStart::Auto,
/// as the settings say, without it)
void readStart(const QJsonObject& object, const QString& field, ElementKind& kind,
               QStringList& problems) {
    const QJsonValue first = object.value(QStringLiteral("first"));
    if (!first.isUndefined()) {
        if (!first.isBool()) {
            addProblem(problems, field + QStringLiteral(".first"),
                       QStringLiteral("must be true or false"));
        } else if (first.toBool() && !object.value(QStringLiteral("position")).isUndefined()) {
            addProblem(problems, field + QStringLiteral(".first"),
                       QStringLiteral("a kind that opens its section has no position"));
        } else {
            kind.first = first.toBool();
        }
    }

    const QJsonValue firstPage = object.value(QStringLiteral("firstPage"));
    if (firstPage.isUndefined()) {
        return;
    }
    const std::optional<PageStart> start = firstPage.isString() && !firstPage.toString().isEmpty()
                                               ? pageStartFromName(firstPage.toString())
                                               : std::nullopt;
    if (start) {
        kind.firstPage = *start;
    } else {
        addProblem(problems, field + QStringLiteral(".firstPage"),
                   QStringLiteral("must be \"right\", \"left\" or \"next\""));
    }
}

/// What opens the elements of a kind: "editor", the id of the window of a window kind, or
/// ElementKind::CARD_EDITOR for a text kind of cards
void readEditor(const QJsonObject& object, const QString& field, ElementKind& kind,
                QStringList& problems) {
    const QJsonValue editor = object.value(QStringLiteral("editor"));
    if (kind.form == ElementForm::Window) {
        if (!editor.isString() || !isIdentifier(editor.toString())) {
            addProblem(problems, field + QStringLiteral(".editor"),
                       QStringLiteral("a window kind needs the id of the window that opens it, "
                                      "e.g. \"mindmap\""));
        } else {
            kind.editor = editor.toString();
        }
    } else if (kind.form == ElementForm::Text &&
               editor.toString() == QLatin1String(ElementKind::CARD_EDITOR)) {
        kind.editor = editor.toString();
    } else if (!editor.isUndefined()) {
        addProblem(problems, field + QStringLiteral(".editor"),
                   QStringLiteral("only a window kind has an editor, and a text kind the "
                                  "editor of cards, \"card\""));
    }
}

/// What only a window kind has: "generated", whether a tool makes its elements, and
/// "settings", the settings of its window
void readWindowOptions(const QJsonObject& object, const QString& field, ElementKind& kind,
                       QStringList& problems) {
    const QJsonValue generated = object.value(QStringLiteral("generated"));
    if (!generated.isUndefined()) {
        if (!generated.isBool()) {
            addProblem(problems, field + QStringLiteral(".generated"),
                       QStringLiteral("must be true or false"));
        } else if (kind.form != ElementForm::Window) {
            addProblem(problems, field + QStringLiteral(".generated"),
                       QStringLiteral("only a window kind can be made by a tool"));
        } else {
            kind.generated = generated.toBool();
        }
    }

    const QJsonValue settings = object.value(QStringLiteral("settings"));
    if (!settings.isUndefined()) {
        if (!settings.isObject()) {
            addProblem(problems, field + QStringLiteral(".settings"),
                       QStringLiteral("must be an object"));
        } else if (kind.form != ElementForm::Window) {
            addProblem(problems, field + QStringLiteral(".settings"),
                       QStringLiteral("only a window kind has settings"));
        } else {
            kind.settings = settings.toObject();
        }
    }
}

/// The group of the Workshop the elements of a kind of the Workshop go to: "workshopGroup",
/// "libraries" or "resources"
void readWorkshopGroup(const QJsonObject& object, const QString& field, ElementKind& kind,
                       QStringList& problems) {
    const QJsonValue workshopGroup = object.value(QStringLiteral("workshopGroup"));
    if (workshopGroup.isUndefined()) {
        return;
    }
    const auto group = workshopGroupFromName(workshopGroup.toString());
    if (!workshopGroup.isString() || !group) {
        addProblem(problems, field + QStringLiteral(".workshopGroup"),
                   QStringLiteral("must be \"libraries\" or \"resources\""));
    } else if (!kind.allows(BookPlace::Workshop)) {
        addProblem(problems, field + QStringLiteral(".workshopGroup"),
                   QStringLiteral("only a kind of the Workshop goes to a group of the "
                                  "Workshop"));
    } else {
        kind.workshopGroup = *group;
    }
}

/// Whether a kind is of earlier versions, "retired": its elements are read, and no new ones
/// are offered
void readRetired(const QJsonObject& object, const QString& field, ElementKind& kind,
                 QStringList& problems) {
    const QJsonValue retired = object.value(QStringLiteral("retired"));
    if (retired.isUndefined()) {
        return;
    }
    if (!retired.isBool()) {
        addProblem(problems, field + QStringLiteral(".retired"),
                   QStringLiteral("must be true or false"));
    } else {
        kind.retired = retired.toBool();
    }
}

}  // namespace

std::optional<ElementKind> readKind(const QString& id, const QJsonValue& value,
                                    const QString& directory, QStringList& problems) {
    const QString field = QStringLiteral("kinds.") + id;
    if (!isIdentifier(id)) {
        addProblem(problems, field,
                   QStringLiteral("a kind id has lowercase letters, digits and _, and starts "
                                  "with a letter"));
        return std::nullopt;
    }
    if (bookPlaceFromName(id)) {
        addProblem(problems, field, QStringLiteral("is the name of a place, not a kind id"));
        return std::nullopt;
    }
    if (!value.isObject()) {
        addProblem(problems, field, QStringLiteral("must be an object"));
        return std::nullopt;
    }
    const QJsonObject object = value.toObject();
    checkKeys(object, field,
              {"form", "name", "plural", "words", "icon", "places", "limit", "title",
               "numbering", "template", "position", "first", "firstPage", "editor",
               "generated", "settings", "workshopGroup", "retired", "fields", "chapterRoles"},
              problems);

    ElementKind kind;
    kind.id = id;
    readForm(object, field, kind, problems);
    readNames(object, field, kind, problems);
    readPlaces(object, field, kind, problems);
    readLimit(object, field, kind, problems);
    readTitle(object, field, kind, problems);
    readTemplate(object, field, directory, kind, problems);
    readPosition(object, field, kind, problems);
    readStart(object, field, kind, problems);
    readEditor(object, field, kind, problems);
    card_package::readCardKind(object, field, kind, problems);
    readWindowOptions(object, field, kind, problems);
    readWorkshopGroup(object, field, kind, problems);
    readRetired(object, field, kind, problems);
    return kind;
}

}  // namespace kalahari::core::kind_package
