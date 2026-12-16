// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_project_reading.cpp
/// @brief Book project: reading its .klh file

#include <kalahari/core/book_project.h>

#include <kalahari/core/book_type_package.h>
#include <kalahari/core/card_data.h>
#include <kalahari/core/card_field_set.h>
#include <kalahari/core/cover_material.h>
#include <kalahari/core/detail/book_project_internal.h>
#include <kalahari/core/detail/book_project_reading_internal.h>
#include <kalahari/core/package_json.h>
#include <kalahari/core/publishing_texts.h>

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::core {

namespace klh {

bool isPathInside(const QString& path) {
    if (path.isEmpty() || path.contains(QLatin1Char('\\')) || path.contains(QLatin1Char(':'))) {
        return false;
    }
    const QStringList segments = path.split(QLatin1Char('/'));
    return std::ranges::none_of(segments, [](const QString& segment) {
        return segment.isEmpty() || segment == QLatin1String(".") ||
               segment == QLatin1String("..");
    });
}

std::optional<KindReference> readKindReference(const QJsonValue& value) {
    if (!value.isString()) {
        return std::nullopt;
    }
    std::optional<KindReference> reference = KindReference::parse(value.toString());
    if (!reference || reference->packageId.isEmpty()) {
        return std::nullopt;
    }
    return reference;
}

QString kindReferenceProblem() {
    return QStringLiteral("must be a kind with its package, e.g. \"kalahari.base:chapter\"");
}

Fields::Fields(QJsonObject object, QString field, QStringList& problems)
    : m_rest(std::move(object)), m_field(std::move(field)), m_problems(&problems) {}

QString Fields::path(const char* key) const {
    return m_field.isEmpty() ? QString::fromLatin1(key)
                             : m_field + QLatin1Char('.') + QLatin1String(key);
}

void Fields::problem(const char* key, const QString& message) {
    package_json::addProblem(*m_problems, path(key), message);
}

QJsonValue Fields::take(const char* key) {
    return m_rest.take(QLatin1String(key));
}

QString Fields::string(const char* key, bool required) {
    const QJsonValue value = take(key);
    if (value.isUndefined() && !required) {
        return {};
    }
    if (!value.isString() || (required && value.toString().isEmpty())) {
        problem(key, required ? QStringLiteral("must be a text that is not empty")
                              : QStringLiteral("must be a text"));
        return {};
    }
    return value.toString();
}

QString Fields::oneOf(const char* key, const QStringList& names) {
    QString text = string(key);
    if (text.isEmpty() || names.contains(text)) {
        return text;
    }
    QStringList quoted;
    for (const QString& name : names) {
        quoted << QLatin1Char('"') + name + QLatin1Char('"');
    }
    const QString last = quoted.takeLast();
    problem(key, QStringLiteral("must be %1 or %2").arg(quoted.join(QStringLiteral(", ")), last));
    return {};
}

bool Fields::boolean(const char* key, bool fallback) {
    const QJsonValue value = take(key);
    if (value.isUndefined()) {
        return fallback;
    }
    if (!value.isBool()) {
        problem(key, QStringLiteral("must be true or false"));
        return fallback;
    }
    return value.toBool();
}

std::optional<int> Fields::number(const char* key, int least, bool required) {
    const QJsonValue value = take(key);
    if (value.isUndefined() && !required) {
        return std::nullopt;
    }
    const int number = package_json::isWholeNumber(value) ? value.toInt(least - 1) : least - 1;
    if (number < least) {
        problem(key, QStringLiteral("must be a whole number, %1 or more").arg(least));
        return std::nullopt;
    }
    return number;
}

QDateTime Fields::dateTime(const char* key) {
    const QJsonValue value = take(key);
    if (value.isUndefined()) {
        return {};
    }
    QDateTime result = QDateTime::fromString(value.toString(), Qt::ISODate);
    if (!value.isString() || !result.isValid()) {
        problem(key, QStringLiteral("must be a date and time such as "
                                    "\"2026-10-09T10:00:00Z\""));
        return {};
    }
    return result;
}

QJsonArray Fields::array(const char* key) {
    const QJsonValue value = take(key);
    if (value.isUndefined()) {
        return {};
    }
    if (!value.isArray()) {
        problem(key, QStringLiteral("must be a list"));
        return {};
    }
    return value.toArray();
}

std::optional<QJsonObject> Fields::object(const char* key) {
    const QJsonValue value = take(key);
    if (value.isUndefined()) {
        return std::nullopt;
    }
    if (!value.isObject()) {
        problem(key, QStringLiteral("must be an object"));
        return std::nullopt;
    }
    return value.toObject();
}

void Fields::claim(const char* key, const QString& value, QHash<QString, QString>& owners,
                   const char* what) {
    if (value.isEmpty()) {
        return;
    }
    if (const QString first = owners.value(value); !first.isEmpty()) {
        problem(key, QStringLiteral("'%1' is already the %2 of %3")
                         .arg(value, QLatin1String(what), first));
    } else {
        owners.insert(value, m_field);
    }
}

}  // namespace klh

namespace {

using klh::BOOK_PARTS;
using klh::BookPart;
using klh::Fields;
using klh::Seen;
using klh::isPathInside;
using klh::kindReferenceProblem;
using klh::readBookFile;
using klh::readElements;
using klh::readKindReference;
using package_json::addProblem;
using package_json::isWholeNumber;

/// The number formats and separators of a numbering of captions
const QStringList& captionFormats() {
    static const QStringList formats = {QStringLiteral("1"), QStringLiteral("a"),
                                        QStringLiteral("A"), QStringLiteral("i"),
                                        QStringLiteral("I")};
    return formats;
}

const QStringList& captionSeparatorNames() {
    static const QStringList separators = {QStringLiteral("."), QStringLiteral("\u2013"),
                                           QStringLiteral(":")};
    return separators;
}

const QStringList& referenceNames() {
    static const QStringList names = {QStringLiteral("number"), QStringLiteral("label"),
                                      QStringLiteral("caption"), QStringLiteral("position")};
    return names;
}

/// The labels of captions of @p fields ("labels"), each once
QStringList readCaptionLabels(Fields& fields, QStringList& problems) {
    QStringList labels;
    const QJsonArray array = fields.array("labels");
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(fields.path("labels")).arg(i);
        const QString label =
            array.at(i).isString() ? array.at(i).toString().trimmed() : QString();
        if (label.isEmpty()) {
            addProblem(problems, path, QStringLiteral("must be a text that is not empty"));
        } else if (labels.contains(label)) {
            addProblem(problems, path, QStringLiteral("'%1' is already in the list").arg(label));
        } else {
            labels << label;
        }
    }
    return labels;
}

/// The numbering of the captions of one label, from @p entry
CaptionLabelNumbering readLabelNumbering(Fields& entry) {
    CaptionLabelNumbering label;
    label.label = entry.string("label", true).trimmed();
    if (const QString format = entry.oneOf("format", captionFormats()); !format.isEmpty()) {
        label.format = format;
    }
    label.perChapter = entry.boolean("perChapter", false);
    label.withChapter = entry.boolean("withChapter", false);
    if (const QString separator = entry.oneOf("separator", captionSeparatorNames());
        !separator.isEmpty()) {
        label.separator = separator;
    }
    label.extra = entry.rest();
    return label;
}

/// The captions of a book: its labels, the numbering of each and what a new cross-reference
/// shows
BookCaptions readCaptions(const QJsonObject& object, const QString& field,
                          QStringList& problems) {
    BookCaptions captions;
    Fields fields(object, field, problems);
    captions.labels = readCaptionLabels(fields, problems);
    const QJsonArray numbering = fields.array("numbering");
    for (qsizetype i = 0; i < numbering.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(fields.path("numbering")).arg(i);
        if (!numbering.at(i).isObject()) {
            addProblem(problems, path, QStringLiteral("must be an object"));
            continue;
        }
        Fields entry(numbering.at(i).toObject(), path, problems);
        const CaptionLabelNumbering label = readLabelNumbering(entry);
        const bool known = std::ranges::any_of(
            captions.numbering,
            [&label](const CaptionLabelNumbering& other) { return other.label == label.label; });
        if (known) {
            entry.problem("label",
                          QStringLiteral("'%1' already has its numbering").arg(label.label));
        } else if (!label.label.isEmpty()) {
            captions.numbering << label;
        }
    }
    if (const QString reference = fields.oneOf("reference", referenceNames());
        !reference.isEmpty()) {
        captions.reference = reference;
    }
    captions.extra = fields.rest();
    return captions;
}

/// The number formats of a numbering of notes
const QStringList& noteFormats() {
    static const QStringList formats = {QStringLiteral("1"), QStringLiteral("a"),
                                        QStringLiteral("A"), QStringLiteral("i"),
                                        QStringLiteral("I"), QStringLiteral("*")};
    return formats;
}

/// The numbering of a book's footnotes or endnotes; @p numbering has the defaults
void readNoteNumbering(const QJsonObject& object, const QString& field, NoteNumbering& numbering,
                       QStringList& problems) {
    Fields fields(object, field, problems);
    if (const QString format = fields.oneOf("format", noteFormats()); !format.isEmpty()) {
        numbering.format = format;
    }
    numbering.perChapter = fields.boolean("perChapter", numbering.perChapter);
    numbering.extra = fields.rest();
}

/// The notes of a book: their numbering and the place of the endnotes
BookFootnotes readFootnotes(const QJsonObject& object, const QString& field,
                            QStringList& problems) {
    BookFootnotes footnotes;
    Fields fields(object, field, problems);
    if (const std::optional<QJsonObject> numbering = fields.object("footnotes")) {
        readNoteNumbering(*numbering, fields.path("footnotes"), footnotes.footnotes, problems);
    }
    if (const std::optional<QJsonObject> numbering = fields.object("endnotes")) {
        readNoteNumbering(*numbering, fields.path("endnotes"), footnotes.endnotes, problems);
        // Where they are: a field of the endnotes, the rest of them saved back
        const QJsonValue place = footnotes.endnotes.extra.take(QLatin1String("place"));
        if (place == QJsonValue(QStringLiteral("book"))) {
            footnotes.endnotesAtBookEnd = true;
        } else if (!place.isUndefined() && place != QJsonValue(QStringLiteral("chapter"))) {
            addProblem(problems, fields.path("endnotes") + QStringLiteral(".place"),
                       QStringLiteral("must be \"chapter\" or \"book\""));
        }
    }
    footnotes.extra = fields.rest();
    return footnotes;
}

/// The writer's own fields (BookCustomField) of @p field, each id once
QList<BookCustomField> readCustomFields(const QJsonArray& array, const QString& field,
                                        QStringList& problems) {
    QList<BookCustomField> result;
    QHash<QString, QString> ids;
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(field).arg(i);
        if (!array.at(i).isObject()) {
            addProblem(problems, path, QStringLiteral("must be an object with an id and a name"));
            continue;
        }
        Fields entry(array.at(i).toObject(), path, problems);
        BookCustomField each;
        each.id = entry.string("id", true);
        entry.claim("id", each.id, ids, "id");
        each.name = entry.string("name", true);
        each.value = entry.string("value");
        each.description = entry.string("description");
        each.extra = entry.rest();
        result << each;
    }
    return result;
}

/// The values a book gives the fields of its series, by their ids
QMap<QString, QString> readSeriesFieldValues(Fields& fields) {
    QMap<QString, QString> values;
    const QJsonValue json = fields.take("seriesFieldValues");
    if (json.isUndefined()) {
        return values;
    }
    if (!json.isObject()) {
        fields.problem("seriesFieldValues", QStringLiteral("must be an object of texts"));
        return values;
    }
    const QJsonObject object = json.toObject();
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (!it.value().isString()) {
            fields.problem("seriesFieldValues", QStringLiteral("must be an object of texts"));
            continue;
        }
        values.insert(it.key(), it.value().toString());
    }
    return values;
}

/// The set for publishers of a book, its field "publishingSet"; nullopt without it
std::optional<PublishingSet> readPublishingSet(Fields& fields, QStringList& problems) {
    if (const std::optional<QJsonObject> set = fields.object("publishingSet")) {
        return PublishingSet::fromJson(*set, fields.path("publishingSet"), problems);
    }
    return std::nullopt;
}

ProjectBook readBook(const QJsonValue& value, const QString& field, Seen& seen,
                     QStringList& problems) {
    ProjectBook book;
    if (!value.isObject()) {
        addProblem(problems, field, QStringLiteral("must be an object"));
        return book;
    }
    Fields fields(value.toObject(), field, problems);

    book.id = fields.string("id", true);
    fields.claim("id", book.id, seen.bookIds, "id");
    book.title = fields.string("title");
    book.author = fields.string("author");
    book.language = fields.string("language");
    book.genre = fields.string("genre");
    book.name = fields.string("name");
    book.partsLayer = fields.boolean("partsLayer", true);

    // The id of a set of names, or the writer's own names of the three parts
    const QJsonValue sections = fields.take("sections");
    if (sections.isString() &&
        sections.toString() != QLatin1String(ProjectBook::CUSTOM_SECTIONS)) {
        book.sectionSet = sections.toString();
    } else if (sections.isObject()) {
        Fields names(sections.toObject(), fields.path("sections"), problems);
        book.sectionSet = QString::fromLatin1(ProjectBook::CUSTOM_SECTIONS);
        for (const BookPart& part : BOOK_PARTS) {
            book.sectionNames << names.string(part.key, true);
        }
        book.sectionNamesExtra = names.rest();
    } else if (!sections.isUndefined()) {
        fields.problem("sections", QStringLiteral("must be the id of a set of names, e.g. "
                                                  "\"matter\", or the names of the front, "
                                                  "main and back part"));
    }

    const QJsonValue folder = fields.take("folder");
    if (!folder.isString() || !isPathInside(folder.toString())) {
        fields.problem("folder", QStringLiteral("must be a folder inside the project folder, "
                                                "e.g. \"book\""));
    } else {
        book.folder = folder.toString();
        fields.claim("folder", book.folder, seen.folders, "folder");
    }

    for (const BookPart& part : BOOK_PARTS) {
        book.*part.elements = readElements(fields.array(part.key), fields.path(part.key), seen,
                                           problems);
    }
    const QJsonArray files = fields.array("files");
    for (qsizetype i = 0; i < files.size(); ++i) {
        book.files << readBookFile(files.at(i),
                                   QStringLiteral("%1[%2]").arg(fields.path("files")).arg(i),
                                   seen, problems);
    }
    if (const std::optional<QJsonObject> captions = fields.object("captions")) {
        book.captions = readCaptions(*captions, fields.path("captions"), problems);
    }
    if (const std::optional<QJsonObject> footnotes = fields.object("footnotes")) {
        book.footnotes = readFootnotes(*footnotes, fields.path("footnotes"), problems);
    }
    book.bibliographyStyle = fields.string("bibliographyStyle");
    book.publishingSet = readPublishingSet(fields, problems);
    if (const std::optional<QJsonObject> parts = fields.object("coverParts")) {
        book.coverParts = CoverParts::fromJson(*parts, fields.path("coverParts"), problems);
    }
    book.isbn = fields.string("isbn");
    book.publisher = fields.string("publisher");
    book.customFields =
        readCustomFields(fields.array("customFields"), fields.path("customFields"), problems);
    book.seriesFieldValues = readSeriesFieldValues(fields);
    book.extra = fields.rest();
    return book;
}

/// A relation between cards that the writer named (@p path), after the relations @p before
OwnRelation readOwnRelation(const QJsonObject& object, const QString& path,
                            const QList<OwnRelation>& before, QStringList& problems) {
    Fields entry(object, path, problems);
    OwnRelation relation;
    relation.id = entry.string("id", true);
    relation.kind = entry.string("kind", true);
    relation.otherKind = entry.string("other", true);
    relation.name = entry.string("name", true);
    relation.inverse = entry.string("inverse");
    if (relation.inverse.isEmpty()) {
        relation.inverse = relation.id;
    }
    relation.extra = entry.rest();
    // Its id is none of a package, and none of another one
    const QString& id = relation.id;
    if (!id.isEmpty() && !id.startsWith(QLatin1String(OwnRelation::ID_PREFIX))) {
        entry.problem("id", QStringLiteral("'%1' must start with \"%2\"")
                                .arg(id, QLatin1String(OwnRelation::ID_PREFIX)));
    } else if (std::ranges::any_of(before,
                                   [&id](const OwnRelation& each) { return each.id == id; })) {
        entry.problem("id", QStringLiteral("'%1' is listed twice").arg(id));
    }
    return relation;
}

/// The problems of the inverses of relations @p relations (@p paths): each one of them,
/// between the same kinds the other way round and with the relation as its inverse
void checkOwnInverses(const QList<OwnRelation>& relations, const QStringList& paths,
                      QStringList& problems) {
    for (qsizetype i = 0; i < relations.size(); ++i) {
        const OwnRelation& relation = relations.at(i);
        const auto inverse =
            std::ranges::find_if(relations, [&relation](const OwnRelation& each) {
                return each.id == relation.inverse;
            });
        if (inverse == relations.cend()) {
            addProblem(problems, paths.at(i) + QStringLiteral(".inverse"),
                       QStringLiteral("'%1' is no relation of the list").arg(relation.inverse));
        } else if (inverse->inverse != relation.id || inverse->kind != relation.otherKind ||
                   inverse->otherKind != relation.kind) {
            addProblem(problems, paths.at(i) + QStringLiteral(".inverse"),
                       QStringLiteral("'%1' must be the relation between the same kinds the "
                                      "other way round, with '%2' as its inverse")
                           .arg(relation.inverse, relation.id));
        }
    }
}

/// The relations between cards that the writer named, in the Workshop, each with its inverse
QList<OwnRelation> readOwnRelations(Fields& fields, QStringList& problems) {
    QList<OwnRelation> relations;
    QStringList paths;  // of each of the relations
    const QJsonArray array = fields.array("relations");
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString path = QStringLiteral("%1[%2]").arg(fields.path("relations")).arg(i);
        if (array.at(i).isObject()) {
            relations << readOwnRelation(array.at(i).toObject(), path, relations, problems);
            paths << path;
        } else {
            addProblem(problems, path, QStringLiteral("must be an object with \"id\""));
        }
    }
    checkOwnInverses(relations, paths, problems);
    return relations;
}

/// The Workshop of the project, from @p object of field "workshop"
ProjectWorkshop readWorkshop(const QJsonObject& object, Seen& seen, QStringList& problems) {
    ProjectWorkshop workshop;
    Fields fields(object, QStringLiteral("workshop"), problems);

    workshop.name = fields.string("name");
    workshop.grouped = fields.boolean("grouped", false);
    workshop.elements = readElements(fields.array("elements"), fields.path("elements"), seen,
                                     problems);
    workshop.relations = readOwnRelations(fields, problems);
    workshop.cardFields = card_fields::read(fields.take("cardFields"));
    workshop.extra = fields.rest();
    return workshop;
}

std::optional<ProjectType> readType(const QJsonValue& value, QStringList& problems) {
    const QString field = QStringLiteral("type");
    if (!value.isObject()) {
        addProblem(problems, field,
                   QStringLiteral("must be an object with the id and version of the type"));
        return std::nullopt;
    }
    Fields fields(value.toObject(), field, problems);

    ProjectType type;
    type.id = fields.string("id", true);
    if (!type.id.isEmpty() && !BookTypePackage::isId(type.id)) {
        fields.problem("id", QStringLiteral("must be the id of a package, e.g. "
                                            "\"kalahari.novel\""));
    }
    type.version = fields.string("version");
    type.extra = fields.rest();
    return type;
}

/// The writer's own sets of list formats (BookListSet), each id once
QList<BookListSet> readListSets(const QJsonArray& array, QStringList& problems) {
    QList<BookListSet> sets;
    QHash<QString, QString> ids;
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString path = QStringLiteral("listSets[%1]").arg(i);
        if (!array.at(i).isObject()) {
            addProblem(problems, path, QStringLiteral("must be an object"));
            continue;
        }
        Fields entry(array.at(i).toObject(), path, problems);
        BookListSet set;
        set.id = entry.string("id", true);
        entry.claim("id", set.id, ids, "id");
        set.name = entry.string("name");
        set.definition = entry.string("definition");
        set.extra = entry.rest();
        sets << set;
    }
    return sets;
}

/// The paragraph styles of the project (BookParagraphStyle), each id once
QList<BookParagraphStyle> readParagraphStyles(const QJsonArray& array, QStringList& problems) {
    QList<BookParagraphStyle> styles;
    QHash<QString, QString> ids;
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QString field = QStringLiteral("paragraphStyles[%1]").arg(i);
        if (!array.at(i).isObject()) {
            addProblem(problems, field, QStringLiteral("must be an object"));
            continue;
        }
        Fields fields(array.at(i).toObject(), field, problems);
        BookParagraphStyle style;
        style.id = fields.string("id", true);
        fields.claim("id", style.id, ids, "id");
        style.name = fields.string("name");
        style.baseStyle = fields.string("base");
        style.nextStyle = fields.string("next");
        if (style.baseStyle == style.id && !style.id.isEmpty()) {
            fields.problem("base", QStringLiteral("a style cannot inherit from itself"));
        }
        if (const std::optional<QJsonObject> properties = fields.object("properties")) {
            style.properties = properties->toVariantMap();
        }
        style.extra = fields.rest();
        styles.append(std::move(style));
    }
    return styles;
}

}  // namespace

bool BookProject::isNewerFormat(const QJsonObject& json) {
    const QJsonValue format = json.value(QLatin1String("format"));
    return isWholeNumber(format) && format.toDouble() > FORMAT;
}

bool BookProject::isNewerFormat(const QByteArray& data) {
    const QJsonDocument document = QJsonDocument::fromJson(data);
    return document.isObject() && isNewerFormat(document.object());
}

bool BookProject::isNewerFormatFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && isNewerFormat(file.readAll());
}

bool BookProject::isOlderFormat(const QJsonObject& json) {
    const QJsonValue format = json.value(QLatin1String("format"));
    return format.isUndefined() || (isWholeNumber(format) && format.toDouble() < FORMAT);
}

bool BookProject::isOlderFormatFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    return document.isObject() && isOlderFormat(document.object());
}

std::optional<BookProject> BookProject::fromJson(const QJsonObject& json,
                                                 QStringList& problems) {
    const qsizetype problemsBefore = problems.size();
    Fields fields(json, QString(), problems);

    // The format first: another format may have other fields
    const QJsonValue format = fields.take("format");
    if (!isWholeNumber(format) || format.toInt() != FORMAT) {
        fields.problem("format", QStringLiteral("must be %1, the format this version of "
                                                "Kalahari reads")
                                     .arg(FORMAT));
        return std::nullopt;
    }

    BookProject project;
    project.id = fields.string("id", true);
    project.created = fields.dateTime("created");
    project.modified = fields.dateTime("modified");

    const QJsonValue type = fields.take("type");
    if (!type.isUndefined()) {
        project.type = readType(type, problems);
    }

    const QJsonArray kindList = fields.array("kinds");
    for (qsizetype i = 0; i < kindList.size(); ++i) {
        const QString field = QStringLiteral("kinds[%1]").arg(i);
        const std::optional<KindReference> reference = readKindReference(kindList.at(i));
        if (!reference) {
            addProblem(problems, field, kindReferenceProblem());
        } else if (project.kinds.contains(*reference)) {
            addProblem(problems, field, QStringLiteral("'%1' is already in the list")
                                            .arg(reference->toString()));
        } else {
            project.kinds.append(*reference);
        }
    }

    Seen seen;
    const QJsonValue books = fields.take("books");
    if (!books.isArray() || books.toArray().isEmpty()) {
        fields.problem("books", QStringLiteral("must be a list of at least one book"));
    } else {
        const QJsonArray bookList = books.toArray();
        for (qsizetype i = 0; i < bookList.size(); ++i) {
            project.books.append(
                readBook(bookList.at(i), QStringLiteral("books[%1]").arg(i), seen, problems));
        }
    }

    project.series = fields.string("series");
    if (const std::optional<QJsonObject> workshop = fields.object("workshop")) {
        project.workshop = readWorkshop(*workshop, seen, problems);
    }
    project.paragraphStyles = readParagraphStyles(fields.array("paragraphStyles"), problems);
    project.listSets = readListSets(fields.array("listSets"), problems);
    project.seriesFields =
        readCustomFields(fields.array("seriesFields"), QStringLiteral("seriesFields"), problems);
    project.extra = fields.rest();

    if (problems.size() > problemsBefore) {
        return std::nullopt;
    }
    return project;
}

std::optional<BookProject> BookProject::load(const QString& path, QStringList& problems) {
    const QString field = QFileInfo(path).fileName();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        addProblem(problems, field, QStringLiteral("cannot be read"));
        return std::nullopt;
    }
    return read(file.readAll(), field, problems);
}

std::optional<BookProject> BookProject::read(const QByteArray& data, const QString& name,
                                             QStringList& problems) {
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) {
        addProblem(problems, name,
                   QStringLiteral("not valid JSON: %1 at character %2")
                       .arg(error.errorString())
                       .arg(error.offset));
        return std::nullopt;
    }
    if (!document.isObject()) {
        addProblem(problems, name, QStringLiteral("must be a JSON object"));
        return std::nullopt;
    }
    return fromJson(document.object(), problems);
}

}  // namespace kalahari::core
