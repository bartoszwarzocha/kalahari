// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file publishing_texts.cpp
/// @brief The texts for publishers: their data, lengths, the writer's own templates in the
///        settings and the set of a book (the templates themselves: publishing_texts_templates.cpp)

#include <kalahari/core/publishing_texts.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/cover_material.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/json_fields.h>
#include <kalahari/core/package_json.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/volume_materials.h>

#include <QByteArray>
#include <QChar>
#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpression>
#include <QRegularExpressionMatchIterator>
#include <QSet>
#include <QStringView>
#include <QXmlStreamReader>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace kalahari::core {

namespace {

using json_fields::pathOf;
using json_fields::setOrRemove;
using package_json::addProblem;
using package_json::checkKeys;
using package_json::isIdentifier;
using package_json::isWholeNumber;
using package_json::readText;

/// In place of an empty field of a pattern: "…"
constexpr char16_t ELLIPSIS = u'\u2026';

/// The field of a pattern: {hero}
const QRegularExpression& fieldExpression() {
    static const QRegularExpression expression(QStringLiteral("\\{([a-z][a-z0-9_]*)\\}"));
    return expression;
}

/// Text of @p key, taken out of @p rest; empty when it has none
QString takeString(QJsonObject& rest, const char* key, const QString& field,
                   QStringList& problems) {
    const QJsonValue value = rest.take(QLatin1String(key));
    if (value.isUndefined()) {
        return {};
    }
    if (!value.isString()) {
        addProblem(problems, pathOf(field, key), QStringLiteral("must be a text"));
        return {};
    }
    return value.toString();
}

/// Length of @p key, taken out of @p rest: a whole number, 0 or more; 0 when it has none
int takeLength(QJsonObject& rest, const char* key, const QString& field,
               QStringList& problems) {
    const QJsonValue value = rest.take(QLatin1String(key));
    if (value.isUndefined()) {
        return 0;
    }
    const int length = isWholeNumber(value) ? value.toInt(-1) : -1;
    if (length < 0) {
        addProblem(problems, pathOf(field, key),
                   QStringLiteral("must be a whole number, 0 or more"));
        return 0;
    }
    return length;
}

/// Texts of the list @p key, taken out of @p rest
QStringList takeTexts(QJsonObject& rest, const char* key, const QString& field,
                      QStringList& problems) {
    const QJsonValue value = rest.take(QLatin1String(key));
    if (value.isUndefined()) {
        return {};
    }
    QStringList texts;
    const QJsonArray array = value.toArray();
    const bool allTexts = std::all_of(array.begin(), array.end(),
                                      [](const QJsonValue& each) { return each.isString(); });
    if (!value.isArray() || !allTexts) {
        addProblem(problems, pathOf(field, key), QStringLiteral("must be a list of texts"));
        return {};
    }
    for (const auto& each : array) {
        texts << each.toString();
    }
    return texts;
}

/// Texts of the object @p key by their names, taken out of @p rest
QMap<QString, QString> takeTextMap(QJsonObject& rest, const char* key, const QString& field,
                                   QStringList& problems) {
    const QJsonValue value = rest.take(QLatin1String(key));
    QMap<QString, QString> texts;
    if (value.isUndefined()) {
        return texts;
    }
    const QJsonObject object = value.toObject();
    const bool allTexts = std::all_of(object.begin(), object.end(),
                                      [](const QJsonValue& each) { return each.isString(); });
    if (!value.isObject() || !allTexts) {
        addProblem(problems, pathOf(field, key),
                   QStringLiteral("must be an object of texts by their names"));
        return texts;
    }
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        texts.insert(it.key(), it.value().toString());
    }
    return texts;
}

// ---------------------------------------------------------------------------------------------
// The set
// ---------------------------------------------------------------------------------------------

/// The version of a sentence or a synopsis chosen for the set of @p book: of its volume
/// first, else of the whole series
const ProjectElement* chosenText(const BookProject& project, const ProjectBook& book,
                                 const QString& part) {
    const ProjectElement* ofSeries = nullptr;
    for (const ProjectElement* text : PublishingTexts::versionsOf(project, part, &book)) {
        if (text->publishing.state != QLatin1String(PublishingTexts::CHOSEN)) {
            continue;
        }
        if (!VolumeMaterials::volumeOf(project, *text).isEmpty()) {
            return text;
        }
        if (ofSeries == nullptr) {
            ofSeries = text;
        }
    }
    return ofSeries;
}

/// The description or the tagline chosen for the cover of @p book: of its volume first, else
/// of the whole series; of each, for @p place first, else for another place
const ProjectElement* chosenForCover(const BookProject& project, const ProjectBook& book,
                                     const QString& part, const char* place) {
    const ProjectElement* best = nullptr;
    int bestRank = 0;
    for (const ProjectElement* material : PublishingTexts::versionsOf(project, part, &book)) {
        if (material->cover.state != QLatin1String(CoverMaterial::CHOSEN)) {
            continue;
        }
        const int rank = (VolumeMaterials::volumeOf(project, *material).isEmpty() ? 2 : 0) +
                         (material->cover.place == QLatin1String(place) ? 0 : 1);
        if (best == nullptr || rank < bestRank) {
            best = material;
            bestRank = rank;
        }
    }
    return best;
}

/// The first note about the author in the back part of @p book
const ProjectElement* firstAboutAuthorOf(const ProjectBook& book) {
    const QList<const ProjectElement*> back = allElementsIn(book.backElements);
    const auto note = std::ranges::find_if(back, [](const ProjectElement* element) {
        return element->kind.kindId == QLatin1String(PublishingTexts::ABOUT_AUTHOR_KIND);
    });
    return note == back.cend() ? nullptr : *note;
}

/// The version of @p part chosen for the set, not its pick
const ProjectElement* chosenVersion(const BookProject& project, const ProjectBook& book,
                                    const QString& part) {
    if (part == QLatin1String(PublishingTexts::TAGLINE)) {
        return chosenForCover(project, book, part, CoverMaterial::FRONT);
    }
    if (part == QLatin1String(PublishingTexts::BLURB)) {
        return chosenForCover(project, book, part, CoverMaterial::BACK);
    }
    if (part == QLatin1String(PublishingTexts::ABOUT_AUTHOR)) {
        return firstAboutAuthorOf(book);
    }
    return chosenText(project, book, part);
}

/// Markdown that a paragraph would start with: a heading, a list, a quote
bool startsMarkdown(const QString& paragraph) {
    static const QRegularExpression start(QStringLiteral("^(#|>|[-+*] |\\d+[.)] )"));
    return start.match(paragraph).hasMatch();
}

QJsonArray toQtJson(const nlohmann::json& json) {
    return QJsonDocument::fromJson(QByteArray::fromStdString(json.dump())).array();
}

nlohmann::json toSettingsJson(const QJsonArray& array) {
    const QByteArray text = QJsonDocument(array).toJson(QJsonDocument::Compact);
    return nlohmann::json::parse(text.constBegin(), text.constEnd(), nullptr, false);
}

/// Add to @p linked the ids of each <points> in @p open (its ids separated by spaces)
void addIdsOf(const QStringList& open, QSet<QString>& linked) {
    for (const QString& ids : open) {
        for (const QString& id : ids.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            linked.insert(id);
        }
    }
}

/// Read the next token of @p reader: the ids of each <points> it is in go to @p open, and to
/// @p linked at a text inside them. The tag and its attribute as editor::TEXT_POINTS_TAG and
/// TEXT_POINTS_IDS name them
void readPointsToken(QXmlStreamReader& reader, QStringList& open, QSet<QString>& linked) {
    switch (reader.readNext()) {
    case QXmlStreamReader::StartElement:
        if (reader.name() == QLatin1String("points")) {
            open << reader.attributes().value(QLatin1String("ids")).toString();
        }
        break;
    case QXmlStreamReader::EndElement:
        if (reader.name() == QLatin1String("points") && !open.isEmpty()) {
            open.removeLast();
        }
        break;
    case QXmlStreamReader::Characters:
        if (!open.isEmpty() && !reader.text().trimmed().isEmpty()) {
            addIdsOf(open, linked);
        }
        break;
    default:
        break;
    }
}

}  // namespace

// =============================================================================================
// PublishingData
// =============================================================================================

bool PublishingData::isEmpty() const {
    return part.isEmpty() && state.isEmpty() && templateId.isEmpty() && fields.isEmpty() &&
           !manual && done.isEmpty() && targetCharacters == 0 && targetWords == 0 &&
           extra.isEmpty();
}

QJsonObject PublishingData::toJson() const {
    if (isEmpty()) {
        return {};
    }
    QJsonObject json = extra;
    setOrRemove(json, "part", part);
    setOrRemove(json, "state", state);
    setOrRemove(json, "template", templateId);
    setOrRemove(json, "fields", fields);
    if (manual) {
        json.insert(QStringLiteral("manual"), true);
    } else {
        json.remove(QStringLiteral("manual"));
    }
    setOrRemove(json, "done", done);
    setOrRemove(json, "targetCharacters", targetCharacters);
    setOrRemove(json, "targetWords", targetWords);
    return json;
}

PublishingData PublishingData::fromJson(const QJsonObject& json, const QString& field,
                                        QStringList& problems) {
    QJsonObject rest = json;
    PublishingData data;
    data.part = takeString(rest, "part", field, problems);
    data.state = takeString(rest, "state", field, problems);
    data.templateId = takeString(rest, "template", field, problems);
    data.fields = takeTextMap(rest, "fields", field, problems);
    const QJsonValue manual = rest.take(QStringLiteral("manual"));
    if (!manual.isUndefined() && !manual.isBool()) {
        addProblem(problems, pathOf(field, "manual"), QStringLiteral("must be true or false"));
    }
    data.manual = manual.toBool(false);
    data.done = takeTexts(rest, "done", field, problems);
    data.targetCharacters = takeLength(rest, "targetCharacters", field, problems);
    data.targetWords = takeLength(rest, "targetWords", field, problems);
    data.extra = rest;
    return data;
}

// =============================================================================================
// PublishingSet
// =============================================================================================

QStringList PublishingSet::parts() const {
    QStringList parts;
    for (const QString& part : order) {
        if (PublishingTexts::setParts().contains(part) && !parts.contains(part)) {
            parts << part;
        }
    }
    for (const QString& part : PublishingTexts::setParts()) {
        if (!parts.contains(part)) {
            parts << part;
        }
    }
    return parts;
}

bool PublishingSet::includes(const QString& part) const {
    return !off.contains(part);
}

PublishingSet PublishingSet::withPart(const QString& part, bool on) const {
    PublishingSet set = *this;
    set.off.removeAll(part);
    if (!on && PublishingTexts::setParts().contains(part)) {
        set.off << part;
    }
    return set;
}

PublishingSet PublishingSet::withPartMoved(const QString& part, int step) const {
    PublishingSet set = *this;
    set.order = parts();
    const qsizetype from = set.order.indexOf(part);
    const qsizetype to = from + step;
    if (from < 0 || to < 0 || to >= set.order.size()) {
        return *this;
    }
    set.order.move(from, to);
    return set;
}

PublishingSet PublishingSet::defaults() {
    const auto chosen = SettingsManager::getInstance().get<nlohmann::json>(
        PublishingTexts::SET_SETTING, nlohmann::json::array());
    PublishingSet set;
    for (const auto& part : toQtJson(chosen)) {
        set.order << part.toString();
    }
    const QStringList listed = set.order;
    set.order = set.parts();
    for (const QString& part : PublishingTexts::setParts()) {
        if (!listed.contains(part)) {
            set.off << part;
        }
    }
    return set;
}

QJsonObject PublishingSet::toJson() const {
    QJsonObject json = extra;
    json.insert(QStringLiteral("order"), QJsonArray::fromStringList(order));
    setOrRemove(json, "off", off);
    setOrRemove(json, "picks", picks);
    return json;
}

PublishingSet PublishingSet::fromJson(const QJsonObject& json, const QString& field,
                                      QStringList& problems) {
    QJsonObject rest = json;
    PublishingSet set;
    set.order = takeTexts(rest, "order", field, problems);
    set.off = takeTexts(rest, "off", field, problems);
    set.picks = takeTextMap(rest, "picks", field, problems);
    set.extra = rest;
    return set;
}

// =============================================================================================
// PublishingTexts
// =============================================================================================

const QStringList& PublishingTexts::parts() {
    static const QStringList parts{QString::fromLatin1(PITCH), QString::fromLatin1(SYNOPSIS)};
    return parts;
}

const QStringList& PublishingTexts::setParts() {
    static const QStringList parts{QString::fromLatin1(PITCH), QString::fromLatin1(TAGLINE),
                                   QString::fromLatin1(BLURB), QString::fromLatin1(SYNOPSIS),
                                   QString::fromLatin1(ABOUT_AUTHOR)};
    return parts;
}

bool PublishingTexts::hasPoints(const QString& part) {
    return part == QLatin1String(SYNOPSIS);
}

bool PublishingTexts::hasPattern(const QString& part) {
    return part == QLatin1String(PITCH);
}

bool PublishingTexts::showsPages() {
    return SettingsManager::getInstance().get<bool>(PAGES_SETTING, true);
}

bool PublishingTexts::showsPointBars() {
    return SettingsManager::getInstance().get<bool>(POINT_BARS_SETTING, true);
}

bool PublishingTexts::warnsOfPoints() {
    return SettingsManager::getInstance().get<bool>(POINT_WARNINGS_SETTING, true);
}

QSet<QString> PublishingTexts::linkedPointsOf(const QString& kml) {
    QSet<QString> linked;
    QStringList open;  // the ids of each <points> the reader is in
    QXmlStreamReader reader(QStringLiteral("<root>") + kml + QStringLiteral("</root>"));
    while (!reader.atEnd()) {
        readPointsToken(reader, open, linked);
    }
    return linked;
}

std::string PublishingTexts::targetSettingOf(const QString& part, bool words) {
    return std::string(TARGETS_SETTING) + '.' + part.toStdString() +
           (words ? ".words" : ".characters");
}

int PublishingTexts::defaultTargetOf(const QString& part, bool words) {
    if (!parts().contains(part)) {
        return 0;
    }
    const int target = SettingsManager::getInstance().get<int>(targetSettingOf(part, words), 0);
    return std::max(target, 0);
}

int PublishingTexts::targetOf(const PublishingData& data, const PublishingTemplate* templ,
                              int texts, bool words) {
    const int own = words ? data.targetWords : data.targetCharacters;
    if (own > 0) {
        return own;
    }
    if (templ != nullptr) {
        const int target = words ? templ->targetWords : templ->targetCharacters;
        if (target > 0) {
            return templ->eachText ? target * std::max(texts, 1) : target;
        }
    }
    return defaultTargetOf(data.part, words);
}

double PublishingTexts::pagesOf(int characters) {
    constexpr double TENTHS = 10.0;
    return std::round(characters * TENTHS / PAGE_CHARACTERS) / TENTHS;
}

QString PublishingTexts::composePitch(const QString& pattern,
                                      const QMap<QString, QString>& fields) {
    QString sentence;
    qsizetype from = 0;
    QRegularExpressionMatchIterator it = fieldExpression().globalMatch(pattern);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        sentence += pattern.mid(from, match.capturedStart() - from);
        const QString value = fields.value(match.captured(1)).trimmed();
        sentence += value.isEmpty() ? QString(QChar(ELLIPSIS)) : value;
        from = match.capturedEnd();
    }
    sentence += pattern.mid(from);
    sentence = sentence.simplified();
    // The first letter a capital one, after the quotation marks or the bracket that open it
    static const QString OPENING = QStringLiteral("„“‘«\"'(");
    qsizetype first = 0;
    while (first < sentence.size() && OPENING.contains(sentence.at(first))) {
        ++first;
    }
    if (first < sentence.size() && sentence.at(first).isLetter()) {
        sentence[first] = sentence.at(first).toUpper();
    }
    return sentence;
}

QStringList PublishingTexts::fieldsOf(const QString& pattern) {
    QStringList fields;
    QRegularExpressionMatchIterator it = fieldExpression().globalMatch(pattern);
    while (it.hasNext()) {
        const QString field = it.next().captured(1);
        if (!fields.contains(field)) {
            fields << field;
        }
    }
    return fields;
}

QList<PublishingTemplate> PublishingTexts::ownTemplates() {
    const auto stored = SettingsManager::getInstance().get<nlohmann::json>(
        TEMPLATES_SETTING, nlohmann::json::array());
    QList<PublishingTemplate> templates;
    QSet<QString> ids;
    for (const auto& each : toQtJson(stored)) {
        std::optional<PublishingTemplate> templ = PublishingTemplate::fromOwnJson(each.toObject());
        if (templ && !ids.contains(templ->id)) {
            ids.insert(templ->id);
            templates << *templ;
        }
    }
    return templates;
}

void PublishingTexts::setOwnTemplates(const QList<PublishingTemplate>& templates) {
    QJsonArray array;
    for (const PublishingTemplate& templ : templates) {
        array.append(templ.toOwnJson());
    }
    SettingsManager::getInstance().set<nlohmann::json>(TEMPLATES_SETTING, toSettingsJson(array));
}

QString PublishingTexts::newOwnTemplateId(const QList<PublishingTemplate>& templates) {
    for (int number = 1;; ++number) {
        const QString id = QStringLiteral("t%1").arg(number);
        const bool used = std::any_of(templates.cbegin(), templates.cend(),
                                      [&id](const PublishingTemplate& each) {
                                          return each.id == id;
                                      });
        if (!used) {
            return id;
        }
    }
}

QList<const ProjectElement*> PublishingTexts::textsOf(const BookProject& project,
                                                      const QString& part) {
    QList<const ProjectElement*> texts = allElementsIn(project.workshop.elements);
    texts.removeIf([&part](const ProjectElement* text) { return text->publishing.part != part; });
    return texts;
}

QStringList PublishingTexts::setState(BookProject& project, const QString& elementId,
                                     const QString& state) {
    const QList<ProjectElement*> workshop = allElementsIn(project.workshop.elements);
    const auto text = std::ranges::find_if(
        workshop, [&elementId](const ProjectElement* element) { return element->id == elementId; });
    if (text == workshop.cend()) {
        return {};
    }
    (*text)->publishing.state = state;
    if (state != QLatin1String(CHOSEN)) {
        return {};
    }
    return VolumeMaterials::unchooseOthers(project, **text);
}

QList<const ProjectElement*> PublishingTexts::versionsOf(const BookProject& project,
                                                         const QString& part,
                                                         const ProjectBook* book) {
    QList<const ProjectElement*> versions;
    if (part == QLatin1String(TAGLINE) || part == QLatin1String(BLURB)) {
        versions = allElementsIn(project.workshop.elements);
        versions.removeIf(
            [&part](const ProjectElement* version) { return version->cover.part != part; });
    } else if (parts().contains(part)) {
        versions = textsOf(project, part);
    }
    if (book != nullptr) {
        versions.removeIf([&project, book](const ProjectElement* version) {
            return !VolumeMaterials::isFor(project, *version, *book);
        });
    }
    return versions;
}

const ProjectElement* PublishingTexts::aboutAuthorOf(const ProjectBook& book) {
    return firstAboutAuthorOf(book);
}

QList<PublishingSetPart> PublishingTexts::resolveSet(const BookProject& project,
                                                     const ProjectBook& book,
                                                     const PublishingSet& set) {
    QList<PublishingSetPart> resolved;
    for (const QString& part : set.parts()) {
        PublishingSetPart each{
            .part = part, .elementId = {}, .on = set.includes(part), .picked = false};
        const QString pick = set.picks.value(part);
        const QList<const ProjectElement*> versions = versionsOf(project, part, &book);
        const bool pickIsVersion =
            !pick.isEmpty() &&
            std::any_of(versions.cbegin(), versions.cend(),
                        [&pick](const ProjectElement* version) { return version->id == pick; });
        if (pickIsVersion) {
            each.elementId = pick;
            each.picked = true;
        } else if (const ProjectElement* chosen = chosenVersion(project, book, part)) {
            each.elementId = chosen->id;
        }
        resolved << each;
    }
    return resolved;
}

QString PublishingTexts::setToPlainText(const QString& title, const QString& subtitle,
                                        const QList<PublishingSetText>& parts) {
    QStringList head;
    for (const QString& line : {title.trimmed(), subtitle.trimmed()}) {
        if (!line.isEmpty()) {
            head << line;
        }
    }
    QStringList blocks;
    if (!head.isEmpty()) {
        blocks << head.join(QLatin1Char('\n'));
    }
    for (const PublishingSetText& part : parts) {
        blocks << part.heading.toUpper() + QLatin1Char('\n') + part.text.trimmed();
    }
    return blocks.join(QStringLiteral("\n\n")) + QLatin1Char('\n');
}

QString PublishingTexts::setToMarkdown(const QString& title, const QString& subtitle,
                                       const QList<PublishingSetText>& parts) {
    QStringList blocks;
    if (!title.trimmed().isEmpty()) {
        blocks << QStringLiteral("# ") + title.trimmed();
    }
    if (!subtitle.trimmed().isEmpty()) {
        blocks << subtitle.trimmed();
    }
    for (const PublishingSetText& part : parts) {
        blocks << QStringLiteral("## ") + part.heading.trimmed();
        for (const QString& line : part.text.split(QLatin1Char('\n'))) {
            const QString paragraph = line.trimmed();
            if (!paragraph.isEmpty()) {
                blocks << (startsMarkdown(paragraph) ? QStringLiteral("\\") + paragraph
                                                     : paragraph);
            }
        }
    }
    return blocks.join(QStringLiteral("\n\n")) + QLatin1Char('\n');
}

int PublishingTexts::lengthOf(QStringView text, bool words) {
    return CoverMaterial::lengthOf(text, words);
}

}  // namespace kalahari::core
