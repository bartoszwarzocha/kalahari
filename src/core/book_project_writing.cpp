// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_project_writing.cpp
/// @brief Book project: writing its .klh file

#include <kalahari/core/book_project.h>

#include <kalahari/core/book_type_package.h>
#include <kalahari/core/card_data.h>
#include <kalahari/core/card_field_set.h>
#include <kalahari/core/clipping.h>
#include <kalahari/core/cover_material.h>
#include <kalahari/core/detail/book_project_internal.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/page_start.h>
#include <kalahari/core/publishing_texts.h>
#include <kalahari/core/source_description.h>
#include <kalahari/core/spread.h>

#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRectF>
#include <QSaveFile>

#include <cmath>
#include <functional>
#include <optional>

namespace kalahari::core {

namespace {

using klh::BOOK_PARTS;
using klh::BookPart;
using klh::SCENE_FIELDS;
using klh::SceneField;

/// The places of a highlight are kept to a hundredth of a point
constexpr double POINT_HUNDREDTHS = 100.0;

/// Set @p key to @p value, or take it out when @p value is empty: a text, a list or an object
template <typename Value>
void setOrRemove(QJsonObject& json, const char* key, const Value& value) {
    if (value.isEmpty()) {
        json.remove(QLatin1String(key));
    } else {
        json.insert(QLatin1String(key), value);
    }
}

/// Set @p key to @p number, or take it out when it is not above 0
void setOrRemove(QJsonObject& json, const char* key, int number) {
    if (number > 0) {
        json.insert(QLatin1String(key), number);
    } else {
        json.remove(QLatin1String(key));
    }
}

/// Set @p key to what @p toJson makes of @p data, or take it out when @p data is empty
template <typename Data, typename ToJson>
void setOrRemove(QJsonObject& json, const char* key, const Data& data, ToJson toJson) {
    if (data.isEmpty()) {
        json.remove(QLatin1String(key));
    } else {
        json.insert(QLatin1String(key), std::invoke(toJson, data));
    }
}

/// Set @p key to what @p toJson makes of @p data, or take it out without @p data
template <typename Data, typename ToJson>
void setOrRemove(QJsonObject& json, const char* key, const std::optional<Data>& data,
                 ToJson toJson) {
    if (data) {
        json.insert(QLatin1String(key), std::invoke(toJson, *data));
    } else {
        json.remove(QLatin1String(key));
    }
}

QString dateTimeText(const QDateTime& time) {
    return time.isValid() ? time.toUTC().toString(Qt::ISODate) : QString();
}

/// "origin" of a clipping: where it was cut from
QJsonObject originToJson(const ClippingOrigin& origin) {
    QJsonObject from = origin.extra;
    setOrRemove(from, "element", origin.element);
    setOrRemove(from, "title", origin.title);
    setOrRemove(from, "paragraph", origin.paragraph);
    setOrRemove(from, "before", origin.before);
    setOrRemove(from, "after", origin.after);
    setOrRemove(from, "cut", dateTimeText(origin.cut));
    return from;
}

/// "clipping" of a clipping: where it was cut from and where it was inserted
QJsonObject clippingToJson(const ClippingData& clipping) {
    QJsonObject data = clipping.extra;
    const ClippingOrigin& origin = clipping.origin;
    if (isEmpty(origin) && origin.extra.isEmpty()) {
        data.remove(QLatin1String("origin"));
    } else {
        data.insert(QLatin1String("origin"), originToJson(origin));
    }
    QJsonArray inserted;
    for (const ClippingInsertion& insertion : clipping.inserted) {
        QJsonObject each = insertion.extra;
        setOrRemove(each, "element", insertion.element);
        setOrRemove(each, "at", dateTimeText(insertion.at));
        inserted.append(each);
    }
    setOrRemove(data, "inserted", inserted);
    return data;
}

/// What a card has beside its text, as "card" saves it
QJsonObject cardToJson(const CardData& card) {
    QJsonObject data = card.extra;
    QJsonObject values;
    for (auto it = card.values.constBegin(); it != card.values.constEnd(); ++it) {
        values.insert(it.key(), it.value());
    }
    setOrRemove(data, "values", values);
    setOrRemove(data, "color", card.color);
    QJsonArray portraits;
    for (const CardPortrait& portrait : card.portraits) {
        QJsonObject each = portrait.extra;
        setOrRemove(each, "image", portrait.image);
        setOrRemove(each, "label", portrait.label);
        setOrRemove(each, "style", portrait.style);
        setOrRemove(each, "avatar", portrait.avatar);
        portraits.append(each);
    }
    setOrRemove(data, "portraits", portraits);
    return data;
}

/// What a scene says (the first scene of a text, a scene in the plan), with the fields this
/// version does not know
QJsonObject scenePlotToJson(const ScenePlot& plot) {
    QJsonObject json = plot.extra;
    const QMap<QString, QString> attributes = plot.toAttributes();
    for (const SceneField& field : SCENE_FIELDS) {
        setOrRemove(json, field.key, attributes.value(QLatin1String(field.key)));
    }
    return json;
}

/// What the plot board says of a text ("plot"), with the fields this version does not know
QJsonObject plotToJson(const ElementPlot& plot) {
    QJsonObject json = plot.extra;
    setOrRemove(json, "pov", plot.pov);
    setOrRemove(json, "place", plot.place);
    setOrRemove(json, "time", plot.time);
    setOrRemove(json, "color", plot.color);
    setOrRemove(json, "opening", plot.opening, scenePlotToJson);
    QJsonArray planned;
    for (const PlannedScene& scene : plot.planned) {
        QJsonObject item = scenePlotToJson(scene.plot);
        item.insert(QLatin1String("after"), scene.after);
        planned.append(item);
    }
    setOrRemove(json, "planned", planned);
    return json;
}

/// @p source as the "source" object of an element, the fields the program does not know kept
QJsonObject sourceToJson(const SourceDescription& source) {
    QJsonObject data = source.extra;
    setOrRemove(data, "type", source.type);
    QJsonArray people;
    for (const SourcePerson& person : source.people) {
        QJsonObject each = person.extra;
        each.insert(QLatin1String("name"), person.name);
        setOrRemove(each, "role", person.role);
        people.append(each);
    }
    setOrRemove(data, "people", people);
    for (auto value = source.values.cbegin(); value != source.values.cend(); ++value) {
        data.insert(value.key(), value.value());
    }
    setOrRemove(data, "bibliography", source.bibliography);
    return data;
}

/// @p bookmarks as the "bookmarks" array of an element
QJsonArray bookmarksToJson(const QList<PageBookmark>& bookmarks) {
    QJsonArray array;
    for (const PageBookmark& bookmark : bookmarks) {
        QJsonObject each = bookmark.extra;
        each.insert(QLatin1String("page"), bookmark.page);
        setOrRemove(each, "note", bookmark.note);
        array.append(each);
    }
    return array;
}

/// @p value in points, to a hundredth: the file keeps no more than the screen shows
double roundedPoints(double value) {
    return std::round(value * POINT_HUNDREDTHS) / POINT_HUNDREDTHS;
}

/// @p highlights as the "highlights" array of an element
QJsonArray highlightsToJson(const QList<PdfHighlight>& highlights) {
    QJsonArray array;
    for (const PdfHighlight& highlight : highlights) {
        QJsonObject each = highlight.extra;
        each.insert(QLatin1String("page"), highlight.page);
        QJsonArray areas;
        for (const QRectF& area : highlight.areas) {
            areas.append(QJsonArray{roundedPoints(area.x()), roundedPoints(area.y()),
                                    roundedPoints(area.width()), roundedPoints(area.height())});
        }
        each.insert(QLatin1String("areas"), areas);
        setOrRemove(each, "text", highlight.text);
        setOrRemove(each, "color", highlight.color);
        setOrRemove(each, "note", highlight.note);
        array.append(each);
    }
    return array;
}

/// @p quote as the "quote" object of an element
QJsonObject quoteToJson(const QuoteSource& quote) {
    QJsonObject data = quote.extra;
    setOrRemove(data, "source", quote.source);
    setOrRemove(data, "page", quote.page);
    setOrRemove(data, "author", quote.author);
    setOrRemove(data, "work", quote.work);
    return data;
}

/// The writer's own fields of an element ("fields"): a name and a value each
QJsonArray elementFieldsToJson(const QList<ElementField>& fields) {
    QJsonArray array;
    for (const ElementField& field : fields) {
        QJsonObject each = field.extra;
        each.insert(QLatin1String("name"), field.name);
        each.insert(QLatin1String("value"), field.value);
        array.append(each);
    }
    return array;
}

/// What an element is about ("links"): the id alone while a link says nothing more, as earlier
/// versions read it, else an object with "to" and the details
QJsonArray linksToJson(const QList<ElementLink>& links) {
    QJsonArray array;
    for (const ElementLink& link : links) {
        if (!link.hasDetails()) {
            array.append(link.to);
            continue;
        }
        QJsonObject each = link.extra;
        each.insert(QLatin1String("to"), link.to);
        setOrRemove(each, "role", link.role);
        setOrRemove(each, "paragraph", link.paragraph);
        setOrRemove(each, "excerpt", link.excerpt);
        setOrRemove(each, "note", link.note);
        array.append(each);
    }
    return array;
}

/// What a material of the cover is and where it goes ("cover")
QJsonObject coverToJson(const CoverData& cover) {
    QJsonObject data = cover.extra;
    setOrRemove(data, "part", cover.part);
    setOrRemove(data, "place", cover.place);
    setOrRemove(data, "state", cover.state);
    setOrRemove(data, "author", cover.author);
    setOrRemove(data, "role", cover.role);
    setOrRemove(data, "source", cover.source);
    setOrRemove(data, "date", cover.date);
    setOrRemove(data, "consent", cover.consent);
    setOrRemove(data, "license", cover.license);
    setOrRemove(data, "about", cover.about);
    setOrRemove(data, "targetCharacters", cover.targetCharacters);
    setOrRemove(data, "targetWords", cover.targetWords);
    return data;
}

/// @p element with @p inside, the elements inside it as written
QJsonObject elementToJson(const ProjectElement& element, const QJsonArray& inside) {
    QJsonObject json = element.extra;
    json.insert(QLatin1String("id"), element.id);
    json.insert(QLatin1String("kind"), element.kind.toString());
    json.insert(QLatin1String("title"), element.title);
    setOrRemove(json, "file", element.file);
    setOrRemove(json, "url", element.url);
    setOrRemove(json, "status", element.status);
    // Without the field the text starts as its kind says
    setOrRemove(json, "firstPage", pageStartName(element.firstPage));
    setOrRemove(json, "elements", inside);
    setOrRemove(json, "description", element.description);
    setOrRemove(json, "book", element.bookId);
    setOrRemove(json, "fields", element.fields, elementFieldsToJson);
    setOrRemove(json, "links", element.links, linksToJson);
    // How its picture is shown: its turn, with the fields this version does not know
    QJsonObject view = element.viewExtra;
    if (element.rotation != 0) {
        view.insert(QLatin1String("rotation"), element.rotation);
    }
    setOrRemove(json, "view", view);
    setOrRemove(json, "cover", element.cover, coverToJson);
    setOrRemove(json, "spread", element.spread, &SpreadData::toJson);
    if (isEmpty(element.clipping)) {
        json.remove(QLatin1String("clipping"));
    } else {
        json.insert(QLatin1String("clipping"), clippingToJson(element.clipping));
    }
    setOrRemove(json, "plot", element.plot, plotToJson);
    // A material that is a source: its description, bookmarks, highlights and the page shown
    // last; a quote: where it comes from
    setOrRemove(json, "source", element.source, sourceToJson);
    setOrRemove(json, "bookmarks", element.bookmarks, bookmarksToJson);
    setOrRemove(json, "highlights", element.highlights, highlightsToJson);
    setOrRemove(json, "lastPage", element.lastPage);
    setOrRemove(json, "quote", element.quote, quoteToJson);
    setOrRemove(json, "publishing", element.publishing, &PublishingData::toJson);
    setOrRemove(json, "card", element.card, cardToJson);
    return json;
}

/// @p elements with the elements inside them
QJsonArray elementsToJson(const QList<ProjectElement>& elements) {
    // The lists still being written, the innermost last: an element is written once the
    // elements inside it are
    struct Level {
        const QList<ProjectElement>* elements = nullptr;
        qsizetype next = 0;
        QJsonArray json{};
    };
    QList<Level> levels{Level{.elements = &elements}};
    while (true) {
        if (const Level& level = levels.last(); level.next < level.elements->size()) {
            levels.append(Level{.elements = &level.elements->at(level.next).elements});
            continue;
        }
        const QJsonArray inside = levels.takeLast().json;
        if (levels.isEmpty()) {
            return inside;
        }
        Level& outer = levels.last();
        outer.json.append(elementToJson(outer.elements->at(outer.next), inside));
        ++outer.next;
    }
}

QJsonObject captionsToJson(const BookCaptions& captions) {
    QJsonObject json = captions.extra;
    json.insert(QLatin1String("labels"), QJsonArray::fromStringList(captions.labels));
    QJsonArray numbering;
    for (const CaptionLabelNumbering& label : captions.numbering) {
        QJsonObject entry = label.extra;
        entry.insert(QLatin1String("label"), label.label);
        entry.insert(QLatin1String("format"), label.format);
        entry.insert(QLatin1String("perChapter"), label.perChapter);
        entry.insert(QLatin1String("withChapter"), label.withChapter);
        entry.insert(QLatin1String("separator"), label.separator);
        numbering.append(entry);
    }
    json.insert(QLatin1String("numbering"), numbering);
    json.insert(QLatin1String("reference"), captions.reference);
    return json;
}

QJsonObject noteNumberingToJson(const NoteNumbering& numbering) {
    QJsonObject json = numbering.extra;
    json.insert(QLatin1String("format"), numbering.format);
    json.insert(QLatin1String("perChapter"), numbering.perChapter);
    return json;
}

QJsonObject footnotesToJson(const BookFootnotes& footnotes) {
    QJsonObject json = footnotes.extra;
    json.insert(QLatin1String("footnotes"), noteNumberingToJson(footnotes.footnotes));
    QJsonObject endnotes = noteNumberingToJson(footnotes.endnotes);
    endnotes.insert(QLatin1String("place"), footnotes.endnotesAtBookEnd
                                                ? QStringLiteral("book")
                                                : QStringLiteral("chapter"));
    json.insert(QLatin1String("endnotes"), endnotes);
    return json;
}

/// The writer's own fields as the .klh file has them
QJsonArray customFieldsToJson(const QList<BookCustomField>& fields) {
    QJsonArray array;
    for (const BookCustomField& field : fields) {
        QJsonObject json = field.extra;
        json.insert(QLatin1String("id"), field.id);
        json.insert(QLatin1String("name"), field.name);
        setOrRemove(json, "value", field.value);
        setOrRemove(json, "description", field.description);
        array.append(json);
    }
    return array;
}

/// The writer's own names of the three parts of @p book, with the fields of them this version
/// does not know
QJsonObject sectionNamesToJson(const ProjectBook& book) {
    QJsonObject names = book.sectionNamesExtra;
    for (const BookPart& part : BOOK_PARTS) {
        names.insert(QLatin1String(part.key), book.sectionName(part.place));
    }
    return names;
}

/// The files of a book outside its text, which have no kind and no status
QJsonArray bookFilesToJson(const QList<ProjectElement>& files) {
    QJsonArray array;
    for (const ProjectElement& file : files) {
        QJsonObject each = file.extra;
        each.insert(QLatin1String("id"), file.id);
        each.insert(QLatin1String("title"), file.title);
        each.insert(QLatin1String("file"), file.file);
        array.append(each);
    }
    return array;
}

QJsonObject bookToJson(const ProjectBook& book) {
    QJsonObject json = book.extra;
    json.insert(QLatin1String("id"), book.id);
    json.insert(QLatin1String("title"), book.title);
    json.insert(QLatin1String("author"), book.author);
    json.insert(QLatin1String("language"), book.language);
    json.insert(QLatin1String("genre"), book.genre);
    setOrRemove(json, "name", book.name);
    json.insert(QLatin1String("partsLayer"), book.partsLayer);
    if (book.sectionSet == QLatin1String(ProjectBook::CUSTOM_SECTIONS)) {
        json.insert(QLatin1String("sections"), sectionNamesToJson(book));
    } else {
        setOrRemove(json, "sections", book.sectionSet);
    }
    json.insert(QLatin1String("folder"), book.folder);
    for (const BookPart& part : BOOK_PARTS) {
        json.insert(QLatin1String(part.key), elementsToJson(book.*part.elements));
    }
    setOrRemove(json, "files", book.files, bookFilesToJson);
    setOrRemove(json, "captions", book.captions, captionsToJson);
    setOrRemove(json, "footnotes", book.footnotes, footnotesToJson);
    setOrRemove(json, "bibliographyStyle", book.bibliographyStyle);
    setOrRemove(json, "publishingSet", book.publishingSet, &PublishingSet::toJson);
    setOrRemove(json, "coverParts", book.coverParts, &CoverParts::toJson);
    setOrRemove(json, "isbn", book.isbn);
    setOrRemove(json, "publisher", book.publisher);
    setOrRemove(json, "customFields", book.customFields, customFieldsToJson);
    QJsonObject values;
    for (auto it = book.seriesFieldValues.cbegin(); it != book.seriesFieldValues.cend(); ++it) {
        values.insert(it.key(), it.value());
    }
    setOrRemove(json, "seriesFieldValues", values);
    return json;
}

QJsonObject paragraphStyleToJson(const BookParagraphStyle& style) {
    QJsonObject json = style.extra;
    json.insert(QLatin1String("id"), style.id);
    setOrRemove(json, "name", style.name);
    setOrRemove(json, "base", style.baseStyle);
    json.insert(QLatin1String("next"), style.nextStyle);
    json.insert(QLatin1String("properties"), QJsonObject::fromVariantMap(style.properties));
    return json;
}

/// The relations between cards that the writer named, each inverse saved only when it is
/// another relation
QJsonArray ownRelationsToJson(const QList<OwnRelation>& relations) {
    QJsonArray array;
    for (const OwnRelation& relation : relations) {
        QJsonObject each = relation.extra;
        each.insert(QLatin1String("id"), relation.id);
        each.insert(QLatin1String("kind"), relation.kind);
        each.insert(QLatin1String("other"), relation.otherKind);
        each.insert(QLatin1String("name"), relation.name);
        setOrRemove(each, "inverse",
                    relation.inverse == relation.id ? QString() : relation.inverse);
        array.append(each);
    }
    return array;
}

QJsonObject workshopToJson(const ProjectWorkshop& workshop) {
    QJsonObject json = workshop.extra;
    setOrRemove(json, "name", workshop.name);
    json.insert(QLatin1String("grouped"), workshop.grouped);
    json.insert(QLatin1String("elements"), elementsToJson(workshop.elements));
    setOrRemove(json, "relations", workshop.relations, ownRelationsToJson);
    setOrRemove(json, "cardFields", card_fields::write(workshop.cardFields));
    return json;
}

/// The type of the project: the id and version of its package
QJsonObject typeToJson(const ProjectType& type) {
    QJsonObject json = type.extra;
    json.insert(QLatin1String("id"), type.id);
    setOrRemove(json, "version", type.version);
    return json;
}

/// The writer's own set of list formats
QJsonObject listSetToJson(const BookListSet& set) {
    QJsonObject json = set.extra;
    json.insert(QLatin1String("id"), set.id);
    json.insert(QLatin1String("name"), set.name);
    json.insert(QLatin1String("definition"), set.definition);
    return json;
}

/// @p list with each of its items as @p toJson makes it
template <typename Item, typename ToJson>
QJsonArray arrayOf(const QList<Item>& list, ToJson toJson) {
    QJsonArray array;
    for (const Item& item : list) {
        array.append(toJson(item));
    }
    return array;
}

}  // namespace

QJsonObject BookProject::toJson() const {
    QJsonObject json = extra;
    json.insert(QLatin1String("format"), FORMAT);
    json.insert(QLatin1String("id"), id);
    setOrRemove(json, "created", dateTimeText(created));
    setOrRemove(json, "modified", dateTimeText(modified));
    setOrRemove(json, "type", type, typeToJson);
    QJsonArray kindList;
    for (const KindReference& reference : kinds) {
        kindList.append(reference.toString());
    }
    json.insert(QLatin1String("kinds"), kindList);
    json.insert(QLatin1String("books"), arrayOf(books, bookToJson));
    setOrRemove(json, "series", series);
    json.insert(QLatin1String("workshop"), workshopToJson(workshop));
    // Only a project with styles, list formats and series fields of its own has the fields:
    // other files stay as they were
    setOrRemove(json, "paragraphStyles", arrayOf(paragraphStyles, paragraphStyleToJson));
    setOrRemove(json, "listSets", arrayOf(listSets, listSetToJson));
    setOrRemove(json, "seriesFields", seriesFields, customFieldsToJson);
    return json;
}

bool BookProject::save(const QString& path) const {
    auto& logger = Logger::getInstance();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        logger.error("BookProject::save: cannot write {}: {}", path.toStdString(),
                     file.errorString().toStdString());
        return false;
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        logger.error("BookProject::save: cannot save {}: {}", path.toStdString(),
                     file.errorString().toStdString());
        return false;
    }
    return true;
}

}  // namespace kalahari::core
