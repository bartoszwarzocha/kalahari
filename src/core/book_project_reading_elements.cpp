// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_project_reading_elements.cpp
/// @brief Book project: reading the elements of its .klh file

#include <kalahari/core/detail/book_project_reading_internal.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/card_data.h>
#include <kalahari/core/clipping.h>
#include <kalahari/core/cover_material.h>
#include <kalahari/core/detail/book_project_internal.h>
#include <kalahari/core/package_json.h>
#include <kalahari/core/page_start.h>
#include <kalahari/core/publishing_texts.h>
#include <kalahari/core/source_description.h>
#include <kalahari/core/spread.h>

#include <QRectF>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::core::klh {

namespace {

using package_json::addProblem;
using package_json::isWholeNumber;

/// The numbers of an area of a highlight: left, top, width, height
constexpr qsizetype AREA_NUMBERS = 4;

/// A color of a card: "#RRGGBB"
bool isColor(const QString& text) {
    static const QRegularExpression color(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    return color.match(text).hasMatch();
}

/// The id of the element of @p fields, unique in the project
QString readId(Fields& fields, Seen& seen) {
    const QString id = fields.string("id", true);
    fields.claim("id", id, seen.ids, "id");
    return id;
}

/// The file of the element of @p fields, inside the project folder and of no other element;
/// empty when it has none
QString readFile(Fields& fields, Seen& seen, bool required) {
    const QJsonValue value = fields.take("file");
    if (value.isUndefined() && !required) {
        return {};
    }
    if (!value.isString() || !isPathInside(value.toString())) {
        fields.problem("file", QStringLiteral("must be a path inside the project folder, "
                                              "e.g. \"book/chapter_001.kchapter\""));
        return {};
    }
    const QString file = value.toString();
    fields.claim("file", file, seen.files, "file");
    return file;
}

/// The web address of the element of @p fields: an absolute one, such as "https://..."; empty
/// when it has none
QString readUrl(Fields& fields) {
    const QJsonValue value = fields.take("url");
    if (value.isUndefined()) {
        return {};
    }
    const QUrl url(value.toString(), QUrl::StrictMode);
    if (!value.isString() || !url.isValid() || url.isRelative()) {
        fields.problem("url", QStringLiteral("must be a web address, e.g. "
                                             "\"https://pl.wikipedia.org/wiki/Kalahari\""));
        return {};
    }
    return value.toString();
}

/// The writer's own fields of an element: a name and a value each
QList<ElementField> readElementFields(const QJsonArray& array, const QString& field,
                                      QStringList& problems) {
    QList<ElementField> result;
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(field).arg(i);
        if (!array.at(i).isObject()) {
            addProblem(problems, path, QStringLiteral("must be an object with a name and a value"));
            continue;
        }
        Fields entry(array.at(i).toObject(), path, problems);
        ElementField each;
        each.name = entry.string("name");
        each.value = entry.string("value");
        each.extra = entry.rest();
        result << each;
    }
    return result;
}

/// A link with its details: what it links, how, the paragraph and a note
std::optional<ElementLink> readLinkObject(const QJsonObject& object, const QString& field,
                                          QStringList& problems) {
    QStringList found;
    Fields fields(object, field, found);
    ElementLink link;
    link.to = fields.string("to", true);
    link.role = fields.string("role");
    if (const std::optional<int> paragraph = fields.number("paragraph")) {
        link.paragraph = *paragraph;
    }
    link.excerpt = fields.string("excerpt");
    link.note = fields.string("note");
    link.extra = fields.rest();
    problems << found;
    if (!found.isEmpty()) {
        return std::nullopt;
    }
    return link;
}

/// What an element is about: ids of elements and of sections, or links with their details
/// (ElementLink), each element or section once
QList<ElementLink> readLinks(Fields& fields, QStringList& problems) {
    QList<ElementLink> links;
    const QJsonArray values = fields.array("links");
    for (qsizetype i = 0; i < values.size(); ++i) {
        const QJsonValue value = values.at(i);
        std::optional<ElementLink> link;
        if (value.isString() && !value.toString().isEmpty()) {
            link.emplace();
            link->to = value.toString();
        } else if (value.isObject()) {
            link = readLinkObject(value.toObject(),
                                  QStringLiteral("%1[%2]").arg(fields.path("links")).arg(i),
                                  problems);
            if (!link) {
                return {};
            }
        } else {
            fields.problem("links", QStringLiteral("must be a list of ids of elements and "
                                                   "sections, or of links with \"to\""));
            return {};
        }
        const bool twice = std::ranges::any_of(
            links, [&link](const ElementLink& each) { return each.to == link->to; });
        if (!twice) {
            links << *link;
        }
    }
    return links;
}

/// How the picture of an element is shown: its turn, with the fields of "view" this version
/// does not know
void readView(Fields& fields, ProjectElement& element, QStringList& problems) {
    const std::optional<QJsonObject> view = fields.object("view");
    if (!view) {
        return;
    }
    Fields viewFields(*view, fields.path("view"), problems);
    const QJsonValue rotation = viewFields.take("rotation");
    if (!rotation.isUndefined()) {
        const int degrees = isWholeNumber(rotation) ? rotation.toInt(-1) : -1;
        if (!ProjectElement::isRotation(degrees)) {
            viewFields.problem("rotation", QStringLiteral("must be 0, 90, 180 or 270"));
        } else {
            element.rotation = degrees;
        }
    }
    element.viewExtra = viewFields.rest();
}

/// The settings of a spread: its "spread", each value clamped to what it allows
void readSpread(Fields& fields, ProjectElement& element) {
    if (const std::optional<QJsonObject> spread = fields.object("spread")) {
        element.spread = SpreadData::fromJson(*spread);
    }
}

/// What a material of the cover is and where it goes, with the fields of "cover" this
/// version does not know
void readCover(Fields& fields, ProjectElement& element, QStringList& problems) {
    const std::optional<QJsonObject> cover = fields.object("cover");
    if (!cover) {
        return;
    }
    Fields coverFields(*cover, fields.path("cover"), problems);
    CoverData& data = element.cover;
    data.part = coverFields.string("part");
    data.place = coverFields.string("place");
    data.state = coverFields.string("state");
    data.author = coverFields.string("author");
    data.role = coverFields.string("role");
    data.source = coverFields.string("source");
    data.date = coverFields.string("date");
    data.consent = coverFields.string("consent");
    data.license = coverFields.string("license");
    data.about = coverFields.string("about");
    for (const auto& [key, target] : {std::pair{"targetCharacters", &data.targetCharacters},
                                      std::pair{"targetWords", &data.targetWords}}) {
        if (const std::optional<int> length = coverFields.number(key)) {
            *target = *length;
        }
    }
    data.extra = coverFields.rest();
}

/// Where a clipping was cut from, from the object @p object of "origin"
void readClippingOrigin(const QJsonObject& object, const QString& field, ClippingOrigin& origin,
                        QStringList& problems) {
    Fields originFields(object, field, problems);
    origin.element = originFields.string("element");
    origin.title = originFields.string("title");
    if (const std::optional<int> paragraph = originFields.number("paragraph")) {
        origin.paragraph = *paragraph;
    }
    origin.before = originFields.string("before");
    origin.after = originFields.string("after");
    origin.cut = originFields.dateTime("cut");
    origin.extra = originFields.rest();
}

/// Where a clipping was inserted, from the array "inserted" of @p clippingFields
void readClippingInsertions(Fields& clippingFields, ClippingData& data, QStringList& problems) {
    const QString insertedField = clippingFields.path("inserted");
    const QJsonArray inserted = clippingFields.array("inserted");
    for (qsizetype i = 0; i < inserted.size(); ++i) {
        const QString field = QStringLiteral("%1[%2]").arg(insertedField).arg(i);
        if (!inserted.at(i).isObject()) {
            addProblem(problems, field, QStringLiteral("must be an object"));
            continue;
        }
        Fields insertionFields(inserted.at(i).toObject(), field, problems);
        ClippingInsertion insertion;
        insertion.element = insertionFields.string("element");
        insertion.at = insertionFields.dateTime("at");
        insertion.extra = insertionFields.rest();
        data.inserted << insertion;
    }
}

/// Where a clipping was cut from and where it was inserted, with the fields of "clipping" this
/// version does not know
void readClipping(Fields& fields, ProjectElement& element, QStringList& problems) {
    const std::optional<QJsonObject> clipping = fields.object("clipping");
    if (!clipping) {
        return;
    }
    Fields clippingFields(*clipping, fields.path("clipping"), problems);
    ClippingData& data = element.clipping;
    if (const std::optional<QJsonObject> origin = clippingFields.object("origin")) {
        readClippingOrigin(*origin, clippingFields.path("origin"), data.origin, problems);
    }
    readClippingInsertions(clippingFields, data, problems);
    data.extra = clippingFields.rest();
}

/// The portraits of a card, pictures of the materials or put together from parts:
/// [{"image": "e31", "label": "youth"}, {"label": "main", "style": "flat", "avatar": {...}}]
QList<CardPortrait> readPortraits(Fields& fields, QStringList& problems) {
    QList<CardPortrait> portraits;
    const QJsonArray array = fields.array("portraits");
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(fields.path("portraits")).arg(i);
        if (!array.at(i).isObject()) {
            addProblem(problems, path,
                       QStringLiteral("must be an object with \"image\" or \"avatar\""));
            continue;
        }
        Fields entry(array.at(i).toObject(), path, problems);
        CardPortrait portrait;
        portrait.image = entry.string("image");
        portrait.label = entry.string("label");
        portrait.style = entry.string("style");
        if (const QJsonValue avatar = entry.take("avatar"); avatar.isObject()) {
            portrait.avatar = avatar.toObject();
        } else if (!avatar.isUndefined()) {
            entry.problem("avatar", QStringLiteral("must be an object of the parts and colors"));
        }
        portrait.extra = entry.rest();
        if (portrait.image.isEmpty() && portrait.avatar.isEmpty()) {
            addProblem(problems, path, QStringLiteral("must have \"image\" or \"avatar\""));
        } else {
            portraits << portrait;
        }
    }
    return portraits;
}

/// What a card has beside its text: the values of its fields, its color and its portraits,
/// with the fields of "card" this version does not know
void readCard(Fields& fields, ProjectElement& element, QStringList& problems) {
    const std::optional<QJsonObject> card = fields.object("card");
    if (!card) {
        return;
    }
    Fields cardFields(*card, fields.path("card"), problems);
    CardData& data = element.card;
    const QJsonValue values = cardFields.take("values");
    if (values.isObject()) {
        const QJsonObject object = values.toObject();
        for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
            if (it.value().isString()) {
                data.values.insert(it.key(), it.value().toString());
            } else {
                cardFields.problem("values",
                                   QStringLiteral("'%1' must be a text").arg(it.key()));
            }
        }
    } else if (!values.isUndefined()) {
        cardFields.problem("values", QStringLiteral("must be an object of fields and their "
                                                    "values"));
    }
    data.color = cardFields.string("color");
    if (!data.color.isEmpty() && !isColor(data.color)) {
        cardFields.problem("color", QStringLiteral("must be a color such as \"#c0392b\""));
        data.color.clear();
    }
    data.portraits = readPortraits(cardFields, problems);
    data.extra = cardFields.rest();
}

/// What a scene says (the first scene of a text, a scene in the plan), from the fields of
/// @p fields that have it; the fields this version does not know are kept
ScenePlot readScenePlot(Fields& fields) {
    QMap<QString, QString> attributes;
    for (const SceneField& field : SCENE_FIELDS) {
        if (const QString value = fields.string(field.key); !value.isEmpty()) {
            attributes.insert(QLatin1String(field.key), value);
        }
    }
    ScenePlot plot = ScenePlot::fromAttributes(attributes);
    plot.extra = fields.rest();
    return plot;
}

/// The scenes in the plan of a text, from list @p planned of field @p field
QList<PlannedScene> readPlanned(const QJsonArray& planned, const QString& field,
                                QStringList& problems) {
    QList<PlannedScene> scenes;
    for (qsizetype i = 0; i < planned.size(); ++i) {
        const QString itemField = QStringLiteral("%1[%2]").arg(field).arg(i);
        if (!planned.at(i).isObject()) {
            addProblem(problems, itemField, QStringLiteral("must be an object"));
            continue;
        }
        Fields sceneFields(planned.at(i).toObject(), itemField, problems);
        PlannedScene scene;
        if (const std::optional<int> after = sceneFields.number("after")) {
            scene.after = *after;
        }
        scene.plot = readScenePlot(sceneFields);
        scenes << scene;
    }
    return scenes;
}

/// What the plot board says of a text of a book, with the fields of "plot" this version does
/// not know
void readPlot(Fields& fields, ProjectElement& element, QStringList& problems) {
    const std::optional<QJsonObject> plot = fields.object("plot");
    if (!plot) {
        return;
    }
    Fields plotFields(*plot, fields.path("plot"), problems);
    ElementPlot& data = element.plot;
    data.pov = plotFields.string("pov");
    data.place = plotFields.string("place");
    data.time = plotFields.string("time");
    data.color = plotFields.string("color");
    // The first scene of the text, before any scene break
    if (const std::optional<QJsonObject> opening = plotFields.object("opening")) {
        Fields openingFields(*opening, plotFields.path("opening"), problems);
        data.opening = readScenePlot(openingFields);
    }
    data.planned = readPlanned(plotFields.array("planned"), plotFields.path("planned"), problems);
    data.extra = plotFields.rest();
}

/// The bibliographic description of a material that is a source, with the fields of "source"
/// this version does not know
void readSource(Fields& fields, ProjectElement& element, QStringList& problems) {
    const std::optional<QJsonObject> source = fields.object("source");
    if (!source) {
        return;
    }
    Fields sourceFields(*source, fields.path("source"), problems);
    SourceDescription& data = element.source;
    data.type = sourceFields.string("type");
    const QJsonArray people = sourceFields.array("people");
    for (qsizetype i = 0; i < people.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(sourceFields.path("people")).arg(i);
        if (!people.at(i).isObject()) {
            addProblem(problems, path, QStringLiteral("must be an object with a name"));
            continue;
        }
        Fields personFields(people.at(i).toObject(), path, problems);
        SourcePerson person;
        person.name = personFields.string("name");
        person.role = personFields.string("role");
        person.extra = personFields.rest();
        data.people << person;
    }
    for (const QString& name : SourceDescription::allFields()) {
        const QByteArray key = name.toLatin1();
        data.setValue(name, sourceFields.string(key.constData()));
    }
    data.bibliography = sourceFields.string("bibliography");
    data.extra = sourceFields.rest();
}

/// The place @p value of a highlight: [left, top, width, height] in points, the width and
/// the height above 0; empty for another value
QRectF areaOf(const QJsonValue& value) {
    const QJsonArray numbers = value.toArray();
    if (!value.isArray() || numbers.size() != AREA_NUMBERS ||
        !std::ranges::all_of(numbers, [](const QJsonValue& each) { return each.isDouble(); })) {
        return {};
    }
    const QRectF area(numbers.at(0).toDouble(), numbers.at(1).toDouble(),
                      numbers.at(2).toDouble(), numbers.at(3).toDouble());
    return area.width() > 0 && area.height() > 0 ? area : QRectF();
}

/// The text marked in the PDF file of a material
void readHighlights(Fields& fields, ProjectElement& element, QStringList& problems) {
    const QJsonArray highlights = fields.array("highlights");
    for (qsizetype i = 0; i < highlights.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(fields.path("highlights")).arg(i);
        if (!highlights.at(i).isObject()) {
            addProblem(problems, path, QStringLiteral("must be an object with a page"));
            continue;
        }
        Fields highlightFields(highlights.at(i).toObject(), path, problems);
        PdfHighlight highlight;
        const std::optional<int> page = highlightFields.number("page", 1, true);
        if (!page) {
            continue;
        }
        highlight.page = *page;
        const QJsonArray areas = highlightFields.array("areas");
        for (const auto& each : areas) {
            if (const QRectF area = areaOf(each); !area.isEmpty()) {
                highlight.areas << area;
            }
        }
        if (highlight.areas.isEmpty() || highlight.areas.size() != areas.size()) {
            highlightFields.problem("areas", QStringLiteral("must be a list of [left, top, "
                                                            "width, height] in points"));
            continue;
        }
        highlight.text = highlightFields.string("text");
        highlight.color = highlightFields.string("color");
        highlight.note = highlightFields.string("note");
        highlight.extra = highlightFields.rest();
        element.highlights << highlight;
    }
}

/// The bookmarks of the file of a material and the page shown last
void readBookmarks(Fields& fields, ProjectElement& element, QStringList& problems) {
    const QJsonArray bookmarks = fields.array("bookmarks");
    for (qsizetype i = 0; i < bookmarks.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(fields.path("bookmarks")).arg(i);
        if (!bookmarks.at(i).isObject()) {
            addProblem(problems, path, QStringLiteral("must be an object with a page"));
            continue;
        }
        Fields bookmarkFields(bookmarks.at(i).toObject(), path, problems);
        PageBookmark bookmark;
        const std::optional<int> page = bookmarkFields.number("page", 1, true);
        if (!page) {
            continue;
        }
        bookmark.page = *page;
        bookmark.note = bookmarkFields.string("note");
        bookmark.extra = bookmarkFields.rest();
        element.bookmarks << bookmark;
    }
    if (const std::optional<int> lastPage = fields.number("lastPage")) {
        element.lastPage = *lastPage;
    }
}

/// Where a quote comes from, with the fields of "quote" this version does not know
void readQuote(Fields& fields, ProjectElement& element, QStringList& problems) {
    const std::optional<QJsonObject> quote = fields.object("quote");
    if (!quote) {
        return;
    }
    Fields quoteFields(*quote, fields.path("quote"), problems);
    QuoteSource& data = element.quote;
    data.source = quoteFields.string("source");
    data.page = quoteFields.string("page");
    data.author = quoteFields.string("author");
    data.work = quoteFields.string("work");
    data.extra = quoteFields.rest();
}

/// What a text for publishers is, with the fields of "publishing" this version does not know
void readPublishing(Fields& fields, ProjectElement& element, QStringList& problems) {
    const std::optional<QJsonObject> publishing = fields.object("publishing");
    if (!publishing) {
        return;
    }
    element.publishing =
        PublishingData::fromJson(*publishing, fields.path("publishing"), problems);
}

/// The element @p value of field @p field without the elements inside it: @p inside gets their
/// list, to read after it
ProjectElement readElement(const QJsonValue& value, const QString& field, Seen& seen,
                           QJsonArray& inside, QStringList& problems) {
    ProjectElement element;
    if (!value.isObject()) {
        addProblem(problems, field, QStringLiteral("must be an object"));
        return element;
    }
    Fields fields(value.toObject(), field, problems);

    element.id = readId(fields, seen);

    const QJsonValue kind = fields.take("kind");
    if (const std::optional<KindReference> reference = readKindReference(kind)) {
        element.kind = *reference;
    } else {
        fields.problem("kind", kindReferenceProblem());
    }

    element.title = fields.string("title");
    element.file = readFile(fields, seen, false);
    element.url = readUrl(fields);
    element.status = fields.string("status");
    if (const std::optional<PageStart> firstPage = pageStartFromName(fields.string("firstPage"))) {
        element.firstPage = *firstPage;
    } else {
        fields.problem("firstPage", QStringLiteral("must be \"right\", \"left\" or \"next\""));
    }
    inside = fields.array("elements");
    element.description = fields.string("description");
    element.fields = readElementFields(fields.array("fields"), fields.path("fields"), problems);
    element.links = readLinks(fields, problems);
    readView(fields, element, problems);
    readCover(fields, element, problems);
    readSpread(fields, element);
    readClipping(fields, element, problems);
    readCard(fields, element, problems);
    readPlot(fields, element, problems);
    readSource(fields, element, problems);
    readBookmarks(fields, element, problems);
    readHighlights(fields, element, problems);
    readQuote(fields, element, problems);
    readPublishing(fields, element, problems);
    element.bookId = fields.string("book");
    element.extra = fields.rest();
    return element;
}

}  // namespace

QList<ProjectElement> readElements(const QJsonArray& array, const QString& field, Seen& seen,
                                   QStringList& problems) {
    // The lists still being read, the innermost last: an element is read before the elements
    // inside it, and they before its next sibling
    struct Level {
        QJsonArray json;
        QString field;
        QList<ProjectElement>* elements = nullptr;
        qsizetype next = 0;
    };
    QList<ProjectElement> elements;
    QList<Level> levels{Level{.json = array, .field = field, .elements = &elements}};
    while (!levels.isEmpty()) {
        Level& level = levels.last();
        if (level.next == level.json.size()) {
            levels.removeLast();
            continue;
        }
        const QString path = QStringLiteral("%1[%2]").arg(level.field).arg(level.next);
        QJsonArray inside;
        level.elements->append(readElement(level.json.at(level.next), path, seen, inside,
                                           problems));
        ++level.next;
        if (!inside.isEmpty()) {
            // Nothing joins the list of the element while the elements inside it are read
            QList<ProjectElement>* insideList = &level.elements->last().elements;
            levels.append(Level{.json = inside,
                                .field = path + QStringLiteral(".elements"),
                                .elements = insideList});
        }
    }
    return elements;
}

ProjectElement readBookFile(const QJsonValue& value, const QString& field, Seen& seen,
                            QStringList& problems) {
    ProjectElement file;
    if (!value.isObject()) {
        addProblem(problems, field, QStringLiteral("must be an object"));
        return file;
    }
    Fields fields(value.toObject(), field, problems);
    file.id = readId(fields, seen);
    file.title = fields.string("title");
    file.file = readFile(fields, seen, true);
    file.extra = fields.rest();
    return file;
}

}  // namespace kalahari::core::klh
