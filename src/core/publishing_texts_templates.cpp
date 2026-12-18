// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file publishing_texts_templates.cpp
/// @brief The templates of the texts for publishers: those of the packages of book types, read
///        and checked, and the writer's own, read from and written to JSON

#include <kalahari/core/publishing_texts.h>

#include <kalahari/core/json_fields.h>
#include <kalahari/core/package_json.h>

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1Char>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::core {

namespace {

using json_fields::pathOf;
using json_fields::setOrRemove;
using package_json::addProblem;
using package_json::checkKeys;
using package_json::isIdentifier;
using package_json::isWholeNumber;
using package_json::readText;

/// The path of item @p index of the list of field @p field: "publishingTemplates[2]"
QString pathOf(const QString& field, qsizetype index) {
    return QStringLiteral("%1[%2]").arg(field).arg(index);
}

// ---------------------------------------------------------------------------------------------
// Templates of the packages
// ---------------------------------------------------------------------------------------------

/// The target length of a template: { "characters": 1800, "words": 300 }, both above 0
bool readTarget(const QJsonValue& value, const QString& field, PublishingTemplate& templ,
                QStringList& problems) {
    const QJsonObject target = value.toObject();
    const QJsonValue characters = target.value(QStringLiteral("characters"));
    const QJsonValue words = target.value(QStringLiteral("words"));
    if (!value.isObject() || target.size() != 2 || !isWholeNumber(characters) ||
        !isWholeNumber(words) || characters.toInt() < 1 || words.toInt() < 1) {
        addProblem(problems, field,
                   QStringLiteral("must be the target length in characters and in words, both "
                                  "above 0, e.g. { \"characters\": 1800, \"words\": 300 }"));
        return false;
    }
    templ.targetCharacters = characters.toInt();
    templ.targetWords = words.toInt();
    return true;
}

/// The id of a point or a field: an identifier, unique among @p seen
QString readItemId(const QJsonObject& item, const QString& field, QSet<QString>& seen,
                   QStringList& problems) {
    const QString id = item.value(QStringLiteral("id")).toString();
    if (!isIdentifier(id)) {
        addProblem(problems, pathOf(field, "id"),
                   QStringLiteral("must be lowercase letters, digits and _, e.g. \"hero\""));
    } else if (seen.contains(id)) {
        addProblem(problems, pathOf(field, "id"),
                   QStringLiteral("'%1' is already the id of another one").arg(id));
    }
    seen.insert(id);
    return id;
}

/// The points of a template of a synopsis, or the fields of a template of a sentence: each
/// an id, a name and a hint
template <typename Item>
QList<Item> readItems(const QJsonValue& value, const QString& field, bool hintRequired,
                      QStringList& problems) {
    QList<Item> items;
    if (!value.isArray() || value.toArray().isEmpty()) {
        addProblem(problems, field, QStringLiteral("must be a list that is not empty"));
        return items;
    }
    const QJsonArray array = value.toArray();
    QSet<QString> seen;
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString itemField = pathOf(field, i);
        if (!array.at(i).isObject()) {
            addProblem(problems, itemField, QStringLiteral("must be an object"));
            continue;
        }
        const QJsonObject item = array.at(i).toObject();
        checkKeys(item, itemField, {"id", "name", "hint"}, problems);
        Item read;
        read.id = readItemId(item, itemField, seen, problems);
        read.name = readText(item.value(QStringLiteral("name")), pathOf(itemField, "name"), true,
                             problems);
        read.hint = readText(item.value(QStringLiteral("hint")), pathOf(itemField, "hint"),
                             hintRequired, problems);
        items << read;
    }
    return items;
}

/// Each field that a pattern names is a field of the template, and the English pattern
/// names each field
void checkPattern(const PublishingTemplate& templ, const QString& field,
                  QStringList& problems) {
    QSet<QString> fields;
    for (const PublishingTemplateField& each : templ.fields) {
        fields.insert(each.id);
    }
    for (auto it = templ.pattern.values.constBegin(); it != templ.pattern.values.constEnd();
         ++it) {
        for (const QString& named : PublishingTexts::fieldsOf(it.value())) {
            if (!fields.contains(named)) {
                addProblem(problems, pathOf(field, "pattern") + QLatin1Char('.') + it.key(),
                           QStringLiteral("names {%1}, which is not one of its fields").arg(named));
            }
        }
    }
    const QStringList english = PublishingTexts::fieldsOf(templ.pattern.text(QStringLiteral("en")));
    for (const PublishingTemplateField& each : templ.fields) {
        if (!english.contains(each.id)) {
            addProblem(problems, pathOf(field, "fields"),
                       QStringLiteral("the pattern does not name the field '%1'").arg(each.id));
        }
    }
}

/// Reports @p key of @p json, which a template of @p part does not have
void refuseKey(const QJsonObject& json, const char* key, const QString& field,
               const QString& part, QStringList& problems) {
    if (json.contains(QLatin1String(key))) {
        addProblem(problems, pathOf(field, key),
                   QStringLiteral("a template of a %1 does not have it").arg(part));
    }
}

/// The points of a template of a synopsis, or the hint of the point of each text
void readSynopsisTemplate(const QJsonObject& json, const QString& field,
                          PublishingTemplate& templ, QStringList& problems) {
    for (const char* key : {"pattern", "fields"}) {
        refuseKey(json, key, field, templ.part, problems);
    }
    const QJsonValue eachText = json.value(QStringLiteral("eachText"));
    if (!eachText.isUndefined() && !eachText.isBool()) {
        addProblem(problems, pathOf(field, "eachText"), QStringLiteral("must be true or false"));
    }
    templ.eachText = eachText.toBool(false);
    if (templ.eachText) {
        refuseKey(json, "points", field, QStringLiteral("synopsis of each text"), problems);
        templ.hint = readText(json.value(QStringLiteral("hint")), pathOf(field, "hint"), true,
                              problems);
        return;
    }
    refuseKey(json, "hint", field, QStringLiteral("synopsis with its own points"), problems);
    templ.points = readItems<PublishingTemplatePoint>(json.value(QStringLiteral("points")),
                                                      pathOf(field, "points"), false, problems);
}

/// The pattern of a template of a sentence and its fields
void readPitchTemplate(const QJsonObject& json, const QString& field, PublishingTemplate& templ,
                       QStringList& problems) {
    for (const char* key : {"eachText", "hint", "points"}) {
        refuseKey(json, key, field, templ.part, problems);
    }
    templ.pattern = readText(json.value(QStringLiteral("pattern")), pathOf(field, "pattern"), true,
                             problems);
    templ.fields = readItems<PublishingTemplateField>(json.value(QStringLiteral("fields")),
                                                      pathOf(field, "fields"), true, problems);
    checkPattern(templ, field, problems);
}

// ---------------------------------------------------------------------------------------------
// The writer's own templates
// ---------------------------------------------------------------------------------------------

/// One text of the writer, kept as the English text: shown in every language
LocalizedText ownText(const QJsonValue& value) {
    LocalizedText text;
    const QString plain = value.toString().trimmed();
    if (!plain.isEmpty()) {
        text.values.insert(QStringLiteral("en"), plain);
    }
    return text;
}

QString plainText(const LocalizedText& text) {
    return text.values.value(QStringLiteral("en"));
}

template <typename Item>
QList<Item> readOwnItems(const QJsonValue& value) {
    QList<Item> items;
    for (const auto& each : value.toArray()) {
        const QJsonObject item = each.toObject();
        const QString id = item.value(QStringLiteral("id")).toString();
        if (!id.isEmpty()) {
            items << Item{.id = id,
                          .name = ownText(item.value(QStringLiteral("name"))),
                          .hint = ownText(item.value(QStringLiteral("hint")))};
        }
    }
    return items;
}

template <typename Item>
QJsonArray ownItemsToJson(const QList<Item>& items) {
    QJsonArray array;
    for (const Item& item : items) {
        QJsonObject object{{QStringLiteral("id"), item.id},
                           {QStringLiteral("name"), plainText(item.name)}};
        if (!item.hint.isEmpty()) {
            object.insert(QStringLiteral("hint"), plainText(item.hint));
        }
        array.append(object);
    }
    return array;
}

}  // namespace

// =============================================================================================
// PublishingTemplate
// =============================================================================================

QString PublishingTemplate::reference() const {
    return (isOwn() ? QString::fromLatin1(PublishingTexts::OWN_TEMPLATE_PREFIX) : package) +
           QLatin1Char(':') + id;
}

bool PublishingTemplate::isFor(const QString& typeId) const {
    return !isOwn() || types.isEmpty() || types.contains(typeId);
}

QList<PublishingTemplatePoint> PublishingTemplate::pointsFor(
    const QList<std::pair<QString, QString>>& texts) const {
    if (!eachText) {
        return points;
    }
    QList<PublishingTemplatePoint> each;
    for (const auto& [textId, title] : texts) {
        LocalizedText pointName;
        pointName.values.insert(QStringLiteral("en"), title);
        each << PublishingTemplatePoint{.id = textId, .name = pointName, .hint = hint};
    }
    return each;
}

std::optional<PublishingTemplate> PublishingTemplate::fromPackageJson(const QJsonObject& json,
                                                                      const QString& packageId,
                                                                      const QString& field,
                                                                      QStringList& problems) {
    const qsizetype problemsBefore = problems.size();
    checkKeys(json, field,
              {"id", "part", "name", "target", "eachText", "hint", "points", "pattern", "fields"},
              problems);
    PublishingTemplate templ;
    templ.package = packageId;
    templ.id = json.value(QStringLiteral("id")).toString();
    if (!isIdentifier(templ.id)) {
        addProblem(problems, pathOf(field, "id"),
                   QStringLiteral("must be lowercase letters, digits and _, e.g. \"one_page\""));
    }
    templ.name = readText(json.value(QStringLiteral("name")), pathOf(field, "name"), true,
                          problems);
    readTarget(json.value(QStringLiteral("target")), pathOf(field, "target"), templ, problems);
    templ.part = json.value(QStringLiteral("part")).toString();
    if (templ.part == QLatin1String(PublishingTexts::SYNOPSIS)) {
        readSynopsisTemplate(json, field, templ, problems);
    } else if (templ.part == QLatin1String(PublishingTexts::PITCH)) {
        readPitchTemplate(json, field, templ, problems);
    } else {
        addProblem(problems, pathOf(field, "part"),
                   QStringLiteral("must be \"pitch\" or \"synopsis\""));
    }
    if (problems.size() > problemsBefore) {
        return std::nullopt;
    }
    return templ;
}

QList<PublishingTemplate> PublishingTemplate::listFromPackageJson(const QJsonValue& value,
                                                                  const QString& packageId,
                                                                  QStringList& problems) {
    QList<PublishingTemplate> templates;
    const QString field = QStringLiteral("publishingTemplates");
    if (value.isUndefined()) {
        return templates;
    }
    if (!value.isArray()) {
        addProblem(problems, field, QStringLiteral("must be a list of templates"));
        return templates;
    }
    const QJsonArray array = value.toArray();
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString each = pathOf(field, i);
        if (!array.at(i).isObject()) {
            addProblem(problems, each, QStringLiteral("must be an object"));
            continue;
        }
        std::optional<PublishingTemplate> templ =
            fromPackageJson(array.at(i).toObject(), packageId, each, problems);
        if (!templ) {
            continue;
        }
        const QString id = templ->id;
        const auto sameId = [&id](const PublishingTemplate& other) { return other.id == id; };
        if (std::ranges::any_of(templates, sameId)) {
            addProblem(problems, pathOf(each, "id"),
                       QStringLiteral("'%1' is already the id of another template").arg(id));
            continue;
        }
        templates << *templ;
    }
    return templates;
}

std::optional<PublishingTemplate> PublishingTemplate::fromOwnJson(const QJsonObject& json) {
    QJsonObject rest = json;
    PublishingTemplate templ;
    templ.id = rest.take(QStringLiteral("id")).toString();
    templ.part = rest.take(QStringLiteral("part")).toString();
    if (templ.id.isEmpty() || !PublishingTexts::parts().contains(templ.part)) {
        return std::nullopt;
    }
    templ.name = ownText(rest.take(QStringLiteral("name")));
    for (const auto& type : rest.take(QStringLiteral("types")).toArray()) {
        if (type.isString() && !templ.types.contains(type.toString())) {
            templ.types << type.toString();
        }
    }
    const QJsonObject target = rest.take(QStringLiteral("target")).toObject();
    templ.targetCharacters = std::max(0, target.value(QStringLiteral("characters")).toInt());
    templ.targetWords = std::max(0, target.value(QStringLiteral("words")).toInt());
    templ.eachText = rest.take(QStringLiteral("eachText")).toBool(false);
    templ.hint = ownText(rest.take(QStringLiteral("hint")));
    templ.points = readOwnItems<PublishingTemplatePoint>(rest.take(QStringLiteral("points")));
    templ.pattern = ownText(rest.take(QStringLiteral("pattern")));
    templ.fields = readOwnItems<PublishingTemplateField>(rest.take(QStringLiteral("fields")));
    templ.extra = rest;
    return templ;
}

QJsonObject PublishingTemplate::toOwnJson() const {
    QJsonObject json = extra;
    json.insert(QStringLiteral("id"), id);
    json.insert(QStringLiteral("part"), part);
    json.insert(QStringLiteral("name"), plainText(name));
    setOrRemove(json, "types", types);
    json.insert(QStringLiteral("target"),
                QJsonObject{{QStringLiteral("characters"), targetCharacters},
                            {QStringLiteral("words"), targetWords}});
    if (eachText) {
        json.insert(QStringLiteral("eachText"), true);
    } else {
        json.remove(QStringLiteral("eachText"));
    }
    setOrRemove(json, "hint", plainText(hint));
    setOrRemove(json, "points", ownItemsToJson(points));
    setOrRemove(json, "fields", ownItemsToJson(fields));
    setOrRemove(json, "pattern", plainText(pattern));
    return json;
}

}  // namespace kalahari::core
